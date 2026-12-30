/*
 * Copyright 2026 RenkuOS contributors.
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * The input_server method of shunti IME, from the relay of the RenkuOS port of
 * Mozc. It starts shunti_im, a process of its own that does the conversion,
 * hands it the keys, and makes the BInputServerMethod calls it asks for. A
 * crash of the converter so never takes the input_server down. Kept to C++98
 * so that gcc 2 can build it for x86_gcc2 hybrids.
 *
 * While shunti_im is not running, keys go to the application unchanged.
 */

#include <Autolock.h>
#include <Entry.h>
#include <FindDirectory.h>
#include <Input.h>
#include <LocaleRoster.h>
#include <Locker.h>
#include <Looper.h>
#include <Menu.h>
#include <Message.h>
#include <Messenger.h>
#include <OS.h>
#include <Roster.h>
#include <add-ons/input_server/InputServerMethod.h>

#include <string.h>

#include "relay_protocol.h"


/*!	BInputServerMethod::SetIcon(const uint8* data, size_t size), which sets a
	vector icon, of newer input_servers (RenkuOS #679). It is weak, so it is
	null in input_servers that do not have it, and the add-on still loads.
*/
#if __GNUC__ < 3
extern "C" status_t SetIcon__18BInputServerMethodPCUcUl(
	BInputServerMethod* method, const uint8* data, size_t size);
#pragma weak SetIcon__18BInputServerMethodPCUcUl
#define SetVectorIcon SetIcon__18BInputServerMethodPCUcUl
#else
#if __SIZEOF_SIZE_T__ == 8
#define SET_VECTOR_ICON "_ZN18BInputServerMethod7SetIconEPKhm"
#else
#define SET_VECTOR_ICON "_ZN18BInputServerMethod7SetIconEPKhj"
#endif
extern "C" status_t SetVectorIcon(BInputServerMethod* method,
	const uint8* data, size_t size) __asm__(SET_VECTOR_ICON)
	__attribute__((weak));
#endif


static const uint32 kMsgLaunch = 'SHln';

// The input_server must not wait long for shunti_im.
static const bigtime_t kSendTimeout = 250000;
// shunti_im is started again at most this often when it is gone.
static const bigtime_t kRelaunchInterval = 5000000;

#if __GNUC__ < 3
#define IM_ARCHITECTURE "x86"
#define IM_FALLBACK_DIRECTORY "/boot/system/lib/x86/"
#else
#define IM_ARCHITECTURE NULL
#define IM_FALLBACK_DIRECTORY "/boot/system/lib/"
#endif

static const int32 kIconSize = 16 * 16;


class ShuntiRelayMethod;


class RelayLooper : public BLooper {
public:
								RelayLooper(ShuntiRelayMethod* method);
	virtual						~RelayLooper();

	virtual	void				MessageReceived(BMessage* message);

			// These may be called from any thread.
			status_t			SendToIM(BMessage* message);
			void				SetActive(bool active);
			void				RequestLaunch();
			void				QuitIM();

private:
			void				_Launch();
			void				_SetMenu(BMessage* message);

			ShuntiRelayMethod*	fMethod;
			BLocker				fLock;
			BMessenger			fTarget;
			bool				fActive;
			bigtime_t			fLastLaunch;
			BMenu*				fMenu;
};


class ShuntiRelayMethod : public BInputServerMethod {
public:
								ShuntiRelayMethod();
	virtual						~ShuntiRelayMethod();

	virtual	status_t			InitCheck();
	virtual	filter_result		Filter(BMessage* message, BList* outList);
	virtual	status_t			MethodActivated(bool active);

private:
			RelayLooper*		fLooper;
};


static const uchar*
blank_icon()
{
	static uchar icon[kIconSize];
	memset(icon, B_TRANSPARENT_MAGIC_CMAP8, sizeof(icon));
	return icon;
}


/*!	Whether the first preferred language of the user is Japanese ("ja",
	"ja_JP", ...), as chosen in the Locale preferences or the welcome window.
*/
static bool
japanese_is_preferred()
{
	BLocaleRoster* roster = BLocaleRoster::Default();
	BMessage languages;
	const char* language;
	if (roster == NULL || roster->GetPreferredLanguages(&languages) != B_OK
		|| languages.FindString("language", 0, &language) != B_OK) {
		return false;
	}
	return strncmp(language, "ja", 2) == 0
		&& (language[2] == '\0' || language[2] == '_' || language[2] == '-');
}


//	#pragma mark - RelayLooper


RelayLooper::RelayLooper(ShuntiRelayMethod* method)
	:
	BLooper("shunti IME relay"),
	fMethod(method),
	fLock("shunti IME relay target"),
	fActive(false),
	fLastLaunch(-kRelaunchInterval),
	fMenu(NULL)
{
}


RelayLooper::~RelayLooper()
{
	delete fMenu;
}


status_t
RelayLooper::SendToIM(BMessage* message)
{
	BMessenger target;
	{
		BAutolock _(fLock);
		target = fTarget;
	}
	if (!target.IsValid())
		return B_BAD_VALUE;
	return target.SendMessage(message, (BHandler*)NULL, kSendTimeout);
}


void
RelayLooper::SetActive(bool active)
{
	{
		BAutolock _(fLock);
		fActive = active;
	}
	BMessage message(kMsgMethodActivated);
	message.AddBool("active", active);
	if (SendToIM(&message) != B_OK && active)
		RequestLaunch();
}


void
RelayLooper::RequestLaunch()
{
	PostMessage(kMsgLaunch);
}


void
RelayLooper::QuitIM()
{
	BMessenger(SHUNTI_IM_SIGNATURE).SendMessage(B_QUIT_REQUESTED);
}


void
RelayLooper::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case kMsgLaunch:
			_Launch();
			break;

		case kRelayHello:
		{
			BMessenger looper;
			if (message->FindMessenger("looper", &looper) != B_OK)
				break;
			bool active;
			{
				BAutolock _(fLock);
				fTarget = looper;
				active = fActive;
			}
			BMessage loaded(kMsgMethodLoaded);
			SendToIM(&loaded);
			if (active) {
				BMessage activated(kMsgMethodActivated);
				activated.AddBool("active", true);
				SendToIM(&activated);
			}
			break;
		}

		case kRelayEnqueue:
		{
			BMessage* event = new BMessage;
			if (message->FindMessage("message", event) != B_OK
				|| fMethod->EnqueueMessage(event) != B_OK) {
				delete event;
			}
			break;
		}

		case kRelaySetIcon:
		{
			const void* icon;
			ssize_t size;
			if (message->FindData("icon", B_RAW_TYPE, &icon, &size) != B_OK
				|| size != kIconSize) {
				break;
			}
			// The bitmap also removes the vector icon set before, so it goes
			// first.
			fMethod->SetIcon((const uchar*)icon);
			const void* vectorIcon;
			ssize_t vectorSize;
			if (SetVectorIcon != NULL
				&& message->FindData("vector icon", B_RAW_TYPE, &vectorIcon,
					&vectorSize) == B_OK && vectorSize > 0) {
				SetVectorIcon(fMethod,
					(const uint8*)vectorIcon, vectorSize);
			}
			break;
		}

		case kRelaySetMenu:
			_SetMenu(message);
			break;

		default:
			BLooper::MessageReceived(message);
			break;
	}
}


void
RelayLooper::_Launch()
{
	{
		BAutolock _(fLock);
		if (fTarget.IsValid())
			return;
	}
	bigtime_t now = system_time();
	if (now - fLastLaunch < kRelaunchInterval)
		return;
	fLastLaunch = now;

	// shunti_im is in the lib directory of the installation location of
	// this add-on, the system or the home folder.
	char path[B_PATH_NAME_LENGTH];
	if (find_path_etc((const void*)&blank_icon, NULL, IM_ARCHITECTURE,
			B_FIND_PATH_LIB_DIRECTORY, SHUNTI_IM_RELATIVE_PATH,
			B_FIND_PATH_EXISTING_ONLY, path, sizeof(path)) != B_OK) {
		strlcpy(path, IM_FALLBACK_DIRECTORY SHUNTI_IM_RELATIVE_PATH,
			sizeof(path));
	}

	entry_ref ref;
	if (get_ref_for_path(path, &ref) != B_OK)
		return;

	// shunti_im answers with kRelayHello; it is single launch, so when it
	// runs already the message reaches the running one.
	BMessage registration(kRelayRegister);
	registration.AddMessenger("relay", BMessenger(this));
	be_roster->Launch(&ref, &registration);
}


void
RelayLooper::_SetMenu(BMessage* message)
{
	BMenu* menu = NULL;
	BMessage archive;
	if (message->FindMessage("menu", &archive) == B_OK) {
		BArchivable* object = BMenu::Instantiate(&archive);
		if (object != NULL)
			menu = static_cast<BMenu*>(object);
	}
	BMessenger target;
	message->FindMessenger("target", &target);

	// The input_server keeps the pointer, so the old menu goes only after
	// the new one replaced it.
	fMethod->SetMenu(menu, target);
	delete fMenu;
	fMenu = menu;
}


//	#pragma mark - ShuntiRelayMethod


ShuntiRelayMethod::ShuntiRelayMethod()
	:
	BInputServerMethod("shunti IME", blank_icon()),
	fLooper(NULL)
{
}


ShuntiRelayMethod::~ShuntiRelayMethod()
{
	SetMenu(NULL, BMessenger());
	if (fLooper != NULL) {
		fLooper->QuitIM();
		if (fLooper->Lock())
			fLooper->Quit();
	}
}


status_t
ShuntiRelayMethod::InitCheck()
{
	if (fLooper == NULL) {
		fLooper = new RelayLooper(this);
		fLooper->Run();
		// Otherwise it is started when shunti IME is chosen (SetActive(), Filter()).
		if (japanese_is_preferred())
			fLooper->RequestLaunch();
	}
	return B_OK;
}


filter_result
ShuntiRelayMethod::Filter(BMessage* message, BList* outList)
{
	if (message->what != B_KEY_DOWN && message->what != B_UNMAPPED_KEY_DOWN)
		return B_DISPATCH_MESSAGE;

	// shunti_im decides, and sends the key back if shunti IME has no use for it.
	if (fLooper == NULL || fLooper->SendToIM(message) != B_OK) {
		if (fLooper != NULL)
			fLooper->RequestLaunch();
		return B_DISPATCH_MESSAGE;
	}
	return B_SKIP_MESSAGE;
}


status_t
ShuntiRelayMethod::MethodActivated(bool active)
{
	if (fLooper != NULL)
		fLooper->SetActive(active);
	return BInputServerMethod::MethodActivated(active);
}


extern "C" _EXPORT BInputServerMethod*
instantiate_input_method()
{
	return new ShuntiRelayMethod();
}
