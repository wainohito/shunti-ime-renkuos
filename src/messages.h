// Copyright 2026 RenkuOS contributors.
// SPDX-License-Identifier: BSD-3-Clause
#ifndef SHUNTI_MESSAGES_H_
#define SHUNTI_MESSAGES_H_

#include <SupportDefs.h>

namespace shunti_im {

enum : uint32 {
  kMsgSetMode = 'SHmd',          // Deskbar menu: "on" (bool).
  kMsgSetOption = 'SHop',        // Deskbar menu: "name" (string), "value" (int32).
  kMsgSelectCandidate = 'SHsc',  // Candidate window: "index" (int32).
  kMsgCandidatePage = 'SHpg',    // Candidate window: "forward" (bool).
};

}  // namespace shunti_im

#endif  // SHUNTI_MESSAGES_H_
