// Copyright 2026 RenkuOS contributors.
// SPDX-License-Identifier: BSD-3-Clause

#ifndef SHUNTI_SHUNTI_LOOPER_H_
#define SHUNTI_SHUNTI_LOOPER_H_

#include <Looper.h>
#include <Point.h>

#include <memory>
#include <string>
#include <vector>

#include "candidate_window.h"
#include "method_host.h"
#include "mode_icon.h"

namespace shunti_im {

struct Engine;

// Turns keys into B_INPUT_METHOD_EVENTs with the Composer of shunti IME.
class ShuntiLooper : public BLooper {
 public:
  explicit ShuntiLooper(MethodHost* method);
  ~ShuntiLooper() override;

  void MessageReceived(BMessage* message) override;
  bool QuitRequested() override;

 private:
  void HandleKeyDown(BMessage* message);
  void HandleActivated(bool active);
  void HandleApplicationEvent(BMessage* message);
  // Sends what the Composer has to commit and show.
  void Apply();
  void Finish();
  void SetOn(bool on);

  void StartComposition();
  void StopComposition();
  void Commit(const std::string& text);
  void UpdatePreedit();
  void ClearPreedit();
  void RequestLocation();
  void Enqueue(BMessage* message);

  void UpdateCandidates();
  void ShowCandidatesAtCaret();
  void UpdateDeskbar();

  void ApplyOptions();
  void LoadSettings();
  void SaveSettings() const;

  MethodHost* method_;  // Not owned.
  std::unique_ptr<Engine> engine_;
  CandidateWindow* candidate_window_;

  bool active_ = false;     // The active method of the input_server.
  bool on_ = true;          // Japanese input, not direct input.
  bool composing_ = false;  // B_INPUT_METHOD_STARTED was sent.
  bool has_preedit_ = false;
  bool icon_sent_ = false;
  bool icon_on_ = true;

  bool live_display_ = false;
  bool space_fullwidth_ = true;
  bool private_mode_ = false;
  int32 punctuation_ = 0;

  // Where the application draws the characters of the preedit.
  std::vector<BPoint> locations_;
  std::vector<float> heights_;
  bool has_candidates_ = false;
  CandidateList candidates_;
};

}  // namespace shunti_im

#endif  // SHUNTI_SHUNTI_LOOPER_H_
