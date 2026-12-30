// Copyright 2026 RenkuOS contributors.
// SPDX-License-Identifier: BSD-3-Clause

#ifndef SHUNTI_CANDIDATE_WINDOW_H_
#define SHUNTI_CANDIDATE_WINDOW_H_

#include <Messenger.h>
#include <Point.h>
#include <Window.h>

#include <string>
#include <vector>


namespace shunti_im {

struct CandidateList {
  struct Item {
    std::string value, shortcut, note;
  };
  std::vector<Item> items;  // The page shown.
  int first = 0;            // Index of items[0] among all candidates.
  int selected = -1;        // Among all candidates; -1 for none.
  int total = 0;
  int position = 0;         // Character of the preedit to show it at.
};

class CandidateView;

// The list of candidates, shown next to the text being converted. It never
// takes the focus away from the application the user types in.
//
// All methods may be called from any thread.
class CandidateWindow : public BWindow {
 public:
  // Selections and page changes are sent to `target`.
  explicit CandidateWindow(BMessenger target);

  // Shows `candidates` below (or above) the text at `caret`, whose line is
  // `line_height` high, in screen coordinates.
  void ShowCandidates(const CandidateList& candidates,
                      BPoint caret, float line_height);
  // Moves the window once the application has told where the text is.
  void MoveToCaret(BPoint caret, float line_height);
  void HideCandidates();

  void MessageReceived(BMessage* message) override;

 private:
  void Place(BPoint caret, float line_height);

  CandidateView* view_;
};

}  // namespace shunti_im

#endif  // SHUNTI_CANDIDATE_WINDOW_H_
