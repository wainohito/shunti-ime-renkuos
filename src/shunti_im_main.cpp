// Copyright 2026 RenkuOS contributors.
// SPDX-License-Identifier: BSD-3-Clause
//
// shunti_im: the input method, as a process of its own. See relay_protocol.h.

#include <Application.h>
#include <Autolock.h>
#include <Locker.h>
#include <Menu.h>
#include <Message.h>
#include <MessageRunner.h>
#include <Messenger.h>
#include <fcntl.h>
#include <unistd.h>

#include "method_host.h"
#include "mode_icon.h"
#include "shunti_looper.h"
#include "relay_protocol.h"

namespace shunti_im {
namespace {

// The input_server's event thread waits for the relay; it is never long.
constexpr bigtime_t kSendTimeout = 1000000;
constexpr bigtime_t kCheckInterval = 2000000;
enum : uint32 { kMsgCheckRelay = 'SHck' };

// Sends the calls of the looper to the relay add-on in the input_server.
class RelayHost : public MethodHost {
 public:
  void SetRelay(const BMessenger& relay) {
    BAutolock lock(lock_);
    relay_ = relay;
  }
  bool HasRelay() {
    BAutolock lock(lock_);
    return relay_.IsValid();
  }

  status_t EnqueueMessage(BMessage* message) override {
    BMessage relayed(kRelayEnqueue);
    relayed.AddMessage("message", message);
    const status_t status = Send(&relayed);
    if (status == B_OK) {
      delete message;
    }
    return status;
  }

  status_t SetIcon(const uchar* icon, const uint8* vector_icon,
                   size_t vector_icon_size) override {
    BMessage relayed(kRelaySetIcon);
    relayed.AddData("icon", B_RAW_TYPE, icon, kModeIconSize * kModeIconSize);
    if (vector_icon != nullptr && vector_icon_size > 0) {
      relayed.AddData("vector icon", B_RAW_TYPE, vector_icon,
                      vector_icon_size);
    }
    return Send(&relayed);
  }

  status_t SetMenu(const BMenu* menu, BMessenger target) override {
    BMessage relayed(kRelaySetMenu);
    if (menu != nullptr) {
      BMessage archive;
      if (menu->Archive(&archive, true) == B_OK) {
        relayed.AddMessage("menu", &archive);
      }
    }
    relayed.AddMessenger("target", target);
    return Send(&relayed);
  }

 private:
  status_t Send(BMessage* message) {
    BMessenger relay;
    {
      BAutolock lock(lock_);
      relay = relay_;
    }
    return relay.SendMessage(message, static_cast<BHandler*>(nullptr),
                             kSendTimeout);
  }

  BLocker lock_{"shunti_im relay"};
  BMessenger relay_;
};

class ShuntiImApplication : public BApplication {
 public:
  ShuntiImApplication()
      : BApplication(SHUNTI_IM_SIGNATURE),
        looper_(nullptr),
        check_runner_(nullptr) {}

  ~ShuntiImApplication() override { delete check_runner_; }

  void MessageReceived(BMessage* message) override {
    switch (message->what) {
      case kRelayRegister: {
        BMessenger relay;
        if (message->FindMessenger("relay", &relay) != B_OK) {
          break;
        }
        host_.SetRelay(relay);
        if (looper_ == nullptr) {
          looper_ = new ShuntiLooper(&host_);
          looper_->Run();
        }
        if (check_runner_ == nullptr) {
          BMessage check(kMsgCheckRelay);
          check_runner_ = new BMessageRunner(BMessenger(this), &check,
                                             kCheckInterval);
        }
        // The add-on answers with kMsgMethodLoaded, which (re)sends the
        // icon and the menu.
        BMessage hello(kRelayHello);
        hello.AddMessenger("looper", BMessenger(looper_));
        relay.SendMessage(&hello, static_cast<BHandler*>(nullptr),
                          kSendTimeout);
        break;
      }
      case kMsgCheckRelay:
        // The input_server is gone (restarted, or the add-on unloaded);
        // the next one starts a new shunti_im.
        if (!host_.HasRelay()) {
          PostMessage(B_QUIT_REQUESTED);
        }
        break;
      default:
        BApplication::MessageReceived(message);
        break;
    }
  }

  bool QuitRequested() override {
    if (looper_ != nullptr && looper_->Lock()) {
      // QuitRequested() saves the user data.
      looper_->QuitRequested();
      looper_->Quit();
      looper_ = nullptr;
    }
    return true;
  }

 private:
  RelayHost host_;
  ShuntiLooper* looper_;
  BMessageRunner* check_runner_;
};

}  // namespace
}  // namespace shunti_im

int main() {
#ifdef __i386__
  // The rest is built for SSE2. Without this process the relay add-on passes
  // the keys through.
  __builtin_cpu_init();
  if (!__builtin_cpu_supports("sse2")) return 1;
#endif

  // The relay add-on starts this from the input_server, so it gets every
  // descriptor of the input_server, the keyboard and mouse devices among
  // them. They can only be opened once: held here, they kept a restarted
  // input_server from opening them, and the keyboard stayed dead.
  const int max_fd = getdtablesize();
  for (int fd = STDERR_FILENO + 1; fd < max_fd; ++fd) {
    if (fcntl(fd, F_GETFD) != -1) {
      close(fd);
    }
  }

  shunti_im::ShuntiImApplication application;
  application.Run();
  return 0;
}
