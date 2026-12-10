// The T-Deck's trackball (rolling; its click is the UI's button: user_btn) and keyboard, as
// the key codes the companion UI already takes (KEY_NEXT, KEY_ENTER, ...), one at a time.
#pragma once
#include <stdint.h>

// Backspace gives KEY_CANCEL: UITask goes back a screen. Any other key: TDECK_KEY_ACTIVITY (it
// wakes the screen and keeps it on, nothing else).
#define TDECK_KEY_ACTIVITY 0x7F
// Backspace twice, quickly: TDECK_KEY_HOME (UITask goes all the way back to the Home clock).
// (Backspaces while typing don't count: they delete.)
#define TDECK_KEY_HOME     0x7E

void tdeckKeysBegin();
char tdeckTakeKey();  // 0: none
void tdeckBackDone();  // Backspace's back is done: a second Backspace within 0.5 s from now is Home
bool tdeckKeysPending();  // the trackball has rolled (not taken yet)
void tdeckKeysActive(bool on);  // off: the keyboard isn't asked (screen off)
// Typing (a text field is open): the keyboard's characters as they are, for tdeckTakeChar(),
// not as navigation keys (Space, Backspace, digits...). The trackball still navigates.
void tdeckKeysText(bool on);
char tdeckTakeChar();
bool tdeckTakeKeyPress();
  // a keyboard key was pressed since the last call (not the trackball): its click
// remote access (TDeckNetRemote.cpp): a key as the trackball / keyboard would give it, and
// characters for an open text field
void tdeckKeysInject(char k);
void tdeckKeysInjectChar(char c);  // 0: none; printable ASCII, '\b' (Backspace) or '\r' (Enter)
