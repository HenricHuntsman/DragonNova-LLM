; DragonNova theme — ember/gold 16-colour framebuffer palette.
; Values are R,G,B bytes for CGA/VGA text attributes 0..15, matching
; 02-baremetal-os/fbcon.asm (cga_rgb). Keep the two in sync.
;
; attr  name          RGB
; 0     black         00 00 00
; 1     ember-blue    0A 0E 28
; 2     deep-teal     00 5A 50
; 3     teal          00 8C 96
; 4     ember-red     B4 28 14
; 5     plum          78 1E 5A
; 6     bronze        8C 46 14
; 7     ash           C8 C8 D2
; 8     slate         46 46 5A
; 9     sky-blue      46 6E C8
; 10    jade          3C B4 78
; 11    aqua          50 DC DC
; 12    flame         FF 5A 28
; 13    orchid        DC 50 B4
; 14    gold          FF B4 28
; 15    white         F0 F0 FA
;
; Named attributes used by the kernel (see os_constants.inc VGA_ATTR_*):
;   VGA_ATTR_BLACK=0  BLUE=1  GREEN=2  CYAN=3  RED=4  MAGENTA=5
;   BROWN=6  GREY=7  DGREY=8  LBLUE=9  LGREEN=10 LCYAN=11
;   LRED=12 LMAGENTA=13 YELLOW=14 WHITE=15