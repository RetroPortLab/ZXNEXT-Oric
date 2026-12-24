#ifndef INPUT_H
#define INPUT_H

#include <stdint.h>

enum { MK_UP = 0x100, MK_DOWN, MK_LEFT, MK_RIGHT, MK_ENTER, MK_ESC, MK_BACK };

#define MISC_RGB15K      0x02   // 15 kHz RGB on the VGA connector (HDMI 480p)
#define MISC_DVI         0x04
#define MISC_REBOOT_NEXT 0x80

void input_init(void);
void input_poll(void);
void input_release_all(void);
void input_spectrum_keys(int on);        // the Next's keyboard the Spectrum's way (or the Oric's)
void input_pravetz(int on);              // the symbols as the Pravetz 8D types them
void input_membrane_release(void);       // every key the Next's keyboard holds let go
void input_key(uint16_t k, int down);    // a key to the Oric (code | 0x100 for E0)
void input_tap(uint16_t k);              // pressed, then let go
int  input_menu_key(void);
void input_menu_push(int k);
int  input_take_menu_toggle(void);
int  input_take_reset(void);
void input_pads(int on);                 // the pads' buttons give their keys
int  input_pads_held(void);              // Start + Z still held after opening the menu
#define PAD_BTNS  12                     // B C Z Y X A Start Mode, then right left down up
#define KEY_SHIFT 0x8000                 // a pad's key, or one learnt: with Shift
#define KEY_CTRL  0x4000                 // ... with CTRL
void input_pad_keys(const uint16_t *keys);   // a key for each button (PAD_BTNS)
char input_key_char(uint16_t k);         // the symbol a key types on this model, or 0
void input_pad_learn(int on);            // the next pad button pressed is remembered
int  input_pad_learnt(void);             // that button (0-7), or -1
void input_learn_key(int on);            // the next key pressed (menu open) is remembered
int  input_learnt_key(void);             // that key (with KEY_SHIFT or KEY_CTRL), or 0

#endif
