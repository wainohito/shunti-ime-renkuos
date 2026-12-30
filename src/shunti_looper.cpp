// Copyright 2026 RenkuOS contributors.
// SPDX-License-Identifier: BSD-3-Clause
//
// The B_INPUT_METHOD_EVENT part is from the RenkuOS port of Mozc.

#include "shunti_looper.h"

#include <File.h>
#include <FindDirectory.h>
#include <InterfaceDefs.h>
#include <Input.h>
#include <Menu.h>
#include <MenuItem.h>
#include <Message.h>
#include <MessageRunner.h>
#include <Messenger.h>
#include <Path.h>
#include <String.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <syslog.h>
#include <unistd.h>

#include <algorithm>
#include <filesystem>

#include "../upstream/desktop/core/composer.h"
#include "../upstream/desktop/core/converter.h"
#include "../upstream/desktop/core/rephrase.h"
#include "../upstream/desktop/core/store.h"
#include "../upstream/desktop/core/text.h"
#include "messages.h"
#include "relay_protocol.h"

namespace shunti_im {
namespace {

namespace fs = std::filesystem;

enum : uint32 { kMsgRelocate = 'SHrl' };

// Some applications tell where the text is only after they have drawn it.
constexpr bigtime_t kRelocateDelay = 150000;
constexpr int kThreads = 2;

const char* const kPunctuation[] = {"、。", "，．", "、．", "，。"};

fs::path UserDirectory() {
  BPath path;
  if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK) {
    path.SetTo("/boot/home/config/settings");
  }
  const fs::path directory = fs::path(path.Path()) / "shunti-ime";
  std::error_code error;
  fs::create_directories(directory, error);
  return directory;
}

// The data directory of the installation location of this program.
fs::path DataDirectory() {
  char path[B_PATH_NAME_LENGTH];
  if (find_path(reinterpret_cast<const void*>(&DataDirectory),
                B_FIND_PATH_DATA_DIRECTORY, "shunti-ime", path,
                sizeof(path)) == B_OK) {
    return path;
  }
  return "/boot/system/data/shunti-ime";
}

// Never unmapped: used until the process ends.
const void* MapFile(const fs::path& path, size_t* size) {
  const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return nullptr;
  struct stat st;
  void* data = MAP_FAILED;
  if (fstat(fd, &st) == 0 && st.st_size > 0) {
    data = mmap(nullptr, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    *size = st.st_size;
  }
  close(fd);
  return data == MAP_FAILED ? nullptr : data;
}

// Raw key codes and bytes of Japanese keyboards; see key_translator.cc of
// the Mozc port.
constexpr int32 kKeyHankakuZenkaku = 0x11;
constexpr uint8 kByteHankakuZenkaku = 0xf3;
constexpr int32 kKeyMuhenkan = 0x6c;
constexpr int32 kKeyHenkan = 0x6d;
constexpr int32 kKeyKatakanaHiragana = 0x6e;
constexpr int32 kKeypadEnter = 0x5b;

bool IsKeypad(int32 key, char byte) {
  static constexpr struct { int32 key; char byte; } kKeys[] = {
      {0x23, '/'}, {0x24, '*'}, {0x25, '-'}, {0x3a, '+'}, {0x37, '7'},
      {0x38, '8'}, {0x39, '9'}, {0x48, '4'}, {0x49, '5'}, {0x4a, '6'},
      {0x58, '1'}, {0x59, '2'}, {0x5a, '3'}, {0x64, '0'}, {0x65, '.'}};
  return std::any_of(std::begin(kKeys), std::end(kKeys), [&](const auto& k) {
    return k.key == key && k.byte == byte;
  });
}

bool TranslateKey(BMessage* message, shunti::KeyEvent* event) {
  using shunti::Key;
  const int32 key = message->GetInt32("key", 0);
  const uint32 modifiers = message->GetInt32("modifiers", 0);
  const char* bytes = message->GetString("bytes", "");
  const uint8 byte = static_cast<uint8>(bytes[0]);
  *event = shunti::KeyEvent();
  event->shift = (modifiers & B_SHIFT_KEY) != 0;
  event->ctrl = (modifiers & B_CONTROL_KEY) != 0;
  // Shortcuts belong to the application.
  if ((modifiers & (B_COMMAND_KEY | B_OPTION_KEY)) != 0) return false;

  if (key == kKeyMuhenkan) { event->key = Key::Muhenkan; return true; }
  if (key == kKeyHenkan) { event->key = Key::Henkan; return true; }
  if (key == kKeypadEnter) { event->key = Key::Enter; return true; }
  if (byte == B_FUNCTION_KEY) {
    switch (key) {
      case B_F6_KEY: event->key = Key::F6; return true;
      case B_F7_KEY: event->key = Key::F7; return true;
      case B_F8_KEY: event->key = Key::F8; return true;
      case B_F9_KEY: event->key = Key::F9; return true;
      case B_F10_KEY: event->key = Key::F10; return true;
      default: return false;
    }
  }
  // Control+letter makes the same bytes as some of the keys below.
  const int32 raw_char = message->GetInt32("raw_char", 0);
  if (event->ctrl && raw_char > 0x20 && raw_char < 0x7f) return false;
  switch (byte) {
    case B_SPACE: event->key = Key::Space; return true;
    case B_RETURN: event->key = Key::Enter; return true;
    case B_BACKSPACE: event->key = Key::Backspace; return true;
    case B_DELETE: event->key = Key::Delete; return true;
    case B_ESCAPE: event->key = Key::Escape; return true;
    case B_TAB: event->key = Key::Tab; return true;
    case B_LEFT_ARROW: event->key = Key::Left; return true;
    case B_RIGHT_ARROW: event->key = Key::Right; return true;
    case B_UP_ARROW: event->key = Key::Up; return true;
    case B_DOWN_ARROW: event->key = Key::Down; return true;
    case B_HOME: event->key = Key::Home; return true;
    case B_END: event->key = Key::End; return true;
    case B_PAGE_UP: event->key = Key::PageUp; return true;
    case B_PAGE_DOWN: event->key = Key::PageDown; return true;
  }
  if (event->ctrl || byte <= 0x20 || byte >= 0x7f || bytes[1] != '\0') {
    return false;
  }
  event->key = Key::Char;
  event->ch = byte;
  event->raw = IsKeypad(key, bytes[0]);
  return true;
}

int32 CountChars(const std::string& utf8) {
  return std::count_if(utf8.begin(), utf8.end(),
                       [](char c) { return (c & 0xc0) != 0x80; });
}

}  // namespace

struct Engine {
  Engine()
      : user(UserDirectory()),
        learning(user / "learned.json"),
        dictionary(user / "userdict.json"),
        style(user / "style.json") {
    const fs::path data = DataDirectory();
    size_t lex_size = 0;
    size_t model_size = 0;
    const void* lex = MapFile(data / "kkc_lex_clean.bin", &lex_size);
    const void* model =
        MapFile(data / "shuntelligence-open-S9.bin", &model_size);
    converter.set_latin_mid2(true);  // S9 was trained with it.
    if (lex == nullptr || model == nullptr ||
        !converter.open(lex, lex_size, model, model_size, kThreads)) {
      syslog(LOG_ERR, "shunti_im: no dictionary or model in %s\n",
             data.c_str());
    } else {
      converter.set_suggest(true);
      std::string table;
      if (shunti::read_file(data / "kkc_variants_clean.tsv", table)) {
        converter.set_variants(table);
      }
      if (shunti::read_file(data / "kkc_proof.tsv", table)) {
        proofreader.load(table);
      }
    }
    composer = std::make_unique<shunti::Composer>(
        converter.ok() ? &converter : nullptr, &learning, &dictionary,
        user / "unknown_words.json");
    composer->set_style_log(&style);
    composer->set_rephrase(&synonyms, &proofreader);
    // Its confirmation has no place in the candidate window yet.
    composer->options.infer_readings = false;
  }

  fs::path user;
  shunti::Converter converter;
  shunti::Learning learning;
  shunti::UserDict dictionary;
  shunti::StyleLog style;
  shunti::Synonyms synonyms;  // Empty: not part of the clean data.
  shunti::Proofreader proofreader;
  std::unique_ptr<shunti::Composer> composer;
};

ShuntiLooper::ShuntiLooper(MethodHost* method)
    : BLooper("shunti IME"),
      method_(method),
      engine_(std::make_unique<Engine>()),
      candidate_window_(new CandidateWindow(BMessenger(this))) {
  LoadSettings();
  ApplyOptions();
}

ShuntiLooper::~ShuntiLooper() {
  if (candidate_window_->Lock()) candidate_window_->Quit();
}

bool ShuntiLooper::QuitRequested() { return true; }

void ShuntiLooper::MessageReceived(BMessage* message) {
  switch (message->what) {
    case B_KEY_DOWN:
    case B_UNMAPPED_KEY_DOWN:
      HandleKeyDown(message);
      break;
    case B_INPUT_METHOD_EVENT:
      HandleApplicationEvent(message);
      break;
    case kMsgMethodLoaded:
      icon_sent_ = false;
      UpdateDeskbar();
      break;
    case kMsgMethodActivated:
      HandleActivated(message->GetBool("active", false));
      break;
    case kMsgSetMode:
      SetOn(message->GetBool("on", true));
      break;
    case kMsgSetOption: {
      const BString name = message->GetString("name", "");
      const int32 value = message->GetInt32("value", 0);
      if (name == "live_display") live_display_ = value != 0;
      if (name == "space_fullwidth") space_fullwidth_ = value != 0;
      if (name == "private_mode") private_mode_ = value != 0;
      if (name == "punctuation" && value >= 0 && value < 4) {
        punctuation_ = value;
      }
      Finish();
      ApplyOptions();
      SaveSettings();
      UpdateDeskbar();
      break;
    }
    case kMsgSelectCandidate:
      engine_->composer->select_candidate(message->GetInt32("index", 0));
      Apply();
      break;
    case kMsgCandidatePage: {
      shunti::KeyEvent event;
      event.key = message->GetBool("forward", true) ? shunti::Key::PageDown
                                                    : shunti::Key::PageUp;
      if (engine_->composer->will_handle(event)) {
        engine_->composer->press(event);
        Apply();
      }
      break;
    }
    case kMsgRelocate:
      if (composing_) RequestLocation();
      break;
    default:
      BLooper::MessageReceived(message);
      break;
  }
}

void ShuntiLooper::HandleKeyDown(BMessage* message) {
  const int32 key = message->GetInt32("key", 0);
  const uint8 byte = static_cast<uint8>(message->GetString("bytes", "")[0]);
  if (key == kKeyHankakuZenkaku && byte == kByteHankakuZenkaku) {
    SetOn(!on_);
    return;
  }
  if (key == kKeyKatakanaHiragana) {
    SetOn(true);
    return;
  }
  shunti::KeyEvent event;
  shunti::Composer& composer = *engine_->composer;
  if (on_ && TranslateKey(message, &event)) {
    if (composer.will_handle(event)) {
      composer.press(event);
      Apply();
      return;
    }
    if (!composer.composing() && event.key != shunti::Key::Char) {
      composer.passthrough(event);
    }
  }
  Enqueue(new BMessage(*message));
}

void ShuntiLooper::HandleActivated(bool active) {
  if (active_ && !active) {
    // Keep what was being typed when the user switches to another method.
    Finish();
  }
  active_ = active;
  if (active) on_ = true;
  UpdateDeskbar();
}

void ShuntiLooper::HandleApplicationEvent(BMessage* message) {
  switch (message->GetInt32("be:opcode", 0)) {
    case B_INPUT_METHOD_LOCATION_REQUEST: {
      locations_.clear();
      heights_.clear();
      BPoint where;
      float height;
      for (int32 i = 0;
           message->FindPoint("be:location_reply", i, &where) == B_OK &&
           message->FindFloat("be:height_reply", i, &height) == B_OK;
           ++i) {
        locations_.push_back(where);
        heights_.push_back(height);
      }
      if (has_candidates_) ShowCandidatesAtCaret();
      break;
    }
    case B_INPUT_METHOD_STOPPED:
      // The application ended the composition (the user clicked elsewhere).
      // It keeps the text it shows, so the Composer forgets it.
      if (!composing_) break;
      engine_->composer->cancel();
      engine_->composer->take_commit();
      composing_ = false;
      has_preedit_ = false;
      has_candidates_ = false;
      candidate_window_->HideCandidates();
      break;
  }
}

void ShuntiLooper::Finish() {
  if (engine_->composer->composing()) engine_->composer->finish();
  Apply();
}

void ShuntiLooper::SetOn(bool on) {
  if (!on) Finish();
  on_ = on;
  UpdateDeskbar();
}

void ShuntiLooper::Apply() {
  // Text to commit and a new preedit can come together: commit first.
  const shunti::u16 commit = engine_->composer->take_commit();
  if (!commit.empty()) Commit(shunti::to_utf8(commit));
  if (!engine_->composer->view().text.empty()) {
    UpdatePreedit();
  } else if (has_preedit_) {
    ClearPreedit();
    StopComposition();
  }
  UpdateCandidates();
}

void ShuntiLooper::StartComposition() {
  if (composing_) return;
  BMessage* message = new BMessage(B_INPUT_METHOD_EVENT);
  message->AddInt32("be:opcode", B_INPUT_METHOD_STARTED);
  message->AddMessenger("be:reply_to", BMessenger(this));
  Enqueue(message);
  composing_ = true;
  locations_.clear();
  heights_.clear();
}

void ShuntiLooper::StopComposition() {
  if (!composing_) return;
  BMessage* message = new BMessage(B_INPUT_METHOD_EVENT);
  message->AddInt32("be:opcode", B_INPUT_METHOD_STOPPED);
  Enqueue(message);
  composing_ = false;
  has_preedit_ = false;
}

void ShuntiLooper::Commit(const std::string& text) {
  StartComposition();
  BMessage* message = new BMessage(B_INPUT_METHOD_EVENT);
  message->AddInt32("be:opcode", B_INPUT_METHOD_CHANGED);
  message->AddString("be:string", text.c_str());
  message->AddBool("be:confirmed", true);
  Enqueue(message);
  StopComposition();
}

void ShuntiLooper::UpdatePreedit() {
  const shunti::View& view = engine_->composer->view();
  const bool was_composing = composing_;
  StartComposition();

  BMessage* message = new BMessage(B_INPUT_METHOD_EVENT);
  message->AddInt32("be:opcode", B_INPUT_METHOD_CHANGED);
  // Clauses and the selection are in bytes; the Composer counts UTF-16.
  const int length = static_cast<int>(view.text.size());
  const auto bytes = [&](int index) {
    return static_cast<int32>(
        shunti::to_utf8(view.text.substr(0, std::clamp(index, 0, length)))
            .size());
  };
  const auto add_clause = [&](int start, int end) {
    if (end <= start) return;
    message->AddInt32("be:clause_start", bytes(start));
    message->AddInt32("be:clause_end", bytes(end));
  };
  int32 selection_start = bytes(view.caret);
  int32 selection_end = selection_start;
  int position = 0;
  for (const shunti::Span& span : view.spans) {
    add_clause(position, span.start);
    add_clause(span.start, span.start + span.len);
    position = span.start + span.len;
    if (span.kind == shunti::SpanKind::Focused) {
      selection_start = bytes(span.start);
      selection_end = bytes(position);
    }
  }
  add_clause(position, length);
  message->AddInt32("be:selection", selection_start);
  message->AddInt32("be:selection", selection_end);
  message->AddString("be:string", shunti::to_utf8(view.text).c_str());
  Enqueue(message);
  has_preedit_ = true;

  RequestLocation();
  if (!was_composing) {
    BMessage relocate(kMsgRelocate);
    BMessageRunner::StartSending(BMessenger(this), &relocate, kRelocateDelay,
                                 1);
  }
}

void ShuntiLooper::ClearPreedit() {
  if (!composing_) return;
  BMessage* message = new BMessage(B_INPUT_METHOD_EVENT);
  message->AddInt32("be:opcode", B_INPUT_METHOD_CHANGED);
  message->AddString("be:string", "");
  Enqueue(message);
  has_preedit_ = false;
}

void ShuntiLooper::RequestLocation() {
  BMessage* message = new BMessage(B_INPUT_METHOD_EVENT);
  message->AddInt32("be:opcode", B_INPUT_METHOD_LOCATION_REQUEST);
  Enqueue(message);
}

void ShuntiLooper::Enqueue(BMessage* message) {
  if (method_->EnqueueMessage(message) != B_OK) delete message;
}

void ShuntiLooper::UpdateCandidates() {
  const shunti::View& view = engine_->composer->view();
  if (!view.cand_open || view.cands.empty() || view.text.empty()) {
    if (has_candidates_) candidate_window_->HideCandidates();
    has_candidates_ = false;
    return;
  }
  const int page = shunti::Composer::PAGE;
  const int total = static_cast<int>(view.cands.size());
  candidates_ = CandidateList();
  candidates_.total = total;
  candidates_.selected = view.cand_sel < total ? view.cand_sel : -1;
  candidates_.first = std::max(candidates_.selected, 0) / page * page;
  for (int i = candidates_.first;
       i < std::min(total, candidates_.first + page); ++i) {
    CandidateList::Item item;
    item.value = shunti::to_utf8(view.cands[i]);
    // Digits choose only once a candidate is selected; before, they are text.
    if (candidates_.selected >= 0) {
      item.shortcut = std::to_string(i - candidates_.first + 1);
    }
    if (i < static_cast<int>(view.cand_notes.size())) {
      item.note = shunti::to_utf8(view.cand_notes[i]);
    }
    candidates_.items.push_back(item);
  }
  candidates_.position = CountChars(shunti::to_utf8(
      view.text.substr(0, std::clamp<int>(view.anchor, 0, view.text.size()))));
  has_candidates_ = true;
  // UpdatePreedit() asked where the text is; until the answer comes, the
  // last known place is good enough.
  if (!locations_.empty()) ShowCandidatesAtCaret();
}

void ShuntiLooper::ShowCandidatesAtCaret() {
  if (locations_.empty()) return;
  const size_t index =
      std::min<size_t>(candidates_.position, locations_.size() - 1);
  candidate_window_->ShowCandidates(candidates_, locations_[index],
                                    heights_[index]);
}

void ShuntiLooper::UpdateDeskbar() {
  // Before the first activation the icon shows what typing will give.
  const bool icon_on = !active_ || on_;
  if (!icon_sent_ || icon_on != icon_on_) {
    const ModeIcons icons =
        MakeModeIcons(icon_on ? InputMode::kHiragana : InputMode::kDirect);
    method_->SetIcon(icons.bitmap.data(), icons.vector.data(),
                     icons.vector.size());
    icon_sent_ = true;
    icon_on_ = icon_on;
  }
  if (!active_) return;

  // The input_server gives the target only to the items of the menu itself,
  // so there are no submenus.
  BMenu menu("shunti IME");
  menu.SetTriggersEnabled(false);
  const auto add_mode = [&](const char* label, bool on) {
    BMessage* message = new BMessage(kMsgSetMode);
    message->AddBool("on", on);
    BMenuItem* item = new BMenuItem(label, message);
    item->SetMarked(on == on_);
    menu.AddItem(item);
  };
  const auto add_option = [&](const char* label, const char* name,
                              int32 next, bool marked) {
    BMessage* message = new BMessage(kMsgSetOption);
    message->AddString("name", name);
    message->AddInt32("value", next);
    BMenuItem* item = new BMenuItem(label, message);
    item->SetMarked(marked);
    menu.AddItem(item);
  };
  add_mode("ひらがな", true);
  add_mode("直接入力", false);
  menu.AddSeparatorItem();
  if (!engine_->converter.ok()) {
    BMenuItem* item = new BMenuItem("変換辞書を読み込めません", nullptr);
    item->SetEnabled(false);
    menu.AddItem(item);
  }
  add_option("ライブ変換", "live_display", !live_display_, live_display_);
  add_option("スペースを全角にする", "space_fullwidth", !space_fullwidth_,
             space_fullwidth_);
  add_option("学習しない", "private_mode", !private_mode_, private_mode_);
  BString punctuation("句読点: ");
  punctuation << kPunctuation[punctuation_];
  add_option(punctuation, "punctuation", (punctuation_ + 1) % 4, false);
  method_->SetMenu(&menu, BMessenger(this));
}

void ShuntiLooper::ApplyOptions() {
  shunti::ComposerOptions& options = engine_->composer->options;
  options.live_display = live_display_;
  options.space_fullwidth = space_fullwidth_;
  options.private_mode = private_mode_;
  options.punct = punctuation_;
}

void ShuntiLooper::LoadSettings() {
  BFile file((engine_->user / "settings").c_str(), B_READ_ONLY);
  BMessage settings;
  if (file.InitCheck() != B_OK || settings.Unflatten(&file) != B_OK) return;
  live_display_ = settings.GetBool("live_display", live_display_);
  space_fullwidth_ = settings.GetBool("space_fullwidth", space_fullwidth_);
  private_mode_ = settings.GetBool("private_mode", private_mode_);
  punctuation_ =
      std::clamp<int32>(settings.GetInt32("punctuation", 0), 0, 3);
}

void ShuntiLooper::SaveSettings() const {
  BMessage settings;
  settings.AddBool("live_display", live_display_);
  settings.AddBool("space_fullwidth", space_fullwidth_);
  settings.AddBool("private_mode", private_mode_);
  settings.AddInt32("punctuation", punctuation_);
  BFile file((engine_->user / "settings").c_str(),
             B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
  if (file.InitCheck() == B_OK) settings.Flatten(&file);
}

}  // namespace shunti_im
