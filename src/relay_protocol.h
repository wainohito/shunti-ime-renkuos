/*
 * Copyright 2026 RenkuOS contributors.
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Messages between the relay add-on in the input_server and shunti_im. Plain
 * C++98: both include it.
 */
#ifndef SHUNTI_RELAY_PROTOCOL_H_
#define SHUNTI_RELAY_PROTOCOL_H_

#define SHUNTI_IM_SIGNATURE "application/x-vnd.RenkuOS-shunti-im"
// Relative to the lib directory of the installation location of the add-on.
#define SHUNTI_IM_RELATIVE_PATH "shunti/shunti_im"

enum {
	// add-on -> shunti_im, the launch message: "relay" (messenger).
	kRelayRegister = 'SHrg',
	// shunti_im -> add-on: "looper" (messenger), where the keys go.
	kRelayHello = 'SHhi',
	// shunti_im -> add-on: "message" (message), for EnqueueMessage().
	kRelayEnqueue = 'SHeq',
	// shunti_im -> add-on: "icon", "vector icon" (B_RAW_TYPE).
	kRelaySetIcon = 'SHic',
	// shunti_im -> add-on: "menu" (archive), "target" (messenger).
	kRelaySetMenu = 'SHmn',

	// add-on -> looper: "active" (bool).
	kMsgMethodActivated = 'SHac',
	// add-on -> looper: a new add-on, which has no icon or menu yet.
	kMsgMethodLoaded = 'SHld'
};

#endif	// SHUNTI_RELAY_PROTOCOL_H_
