#include "audio/tunes.h"

// Note frequencies in Hz, Q = one beat in ms
#define N_C4 262
#define N_E4 330
#define N_GS4 415
#define N_G4 392
#define N_A4 440
#define N_B4 494
#define N_C5 523
#define N_D5 587
#define N_DS5 622
#define N_E5 659
#define N_F5 698
#define N_G5 784
#define N_A5 880
#define N_C6 1047
#define Q 300
using Note = audio::Note;

const Note T_TWINKLE[] = {
  {N_C5,Q},{N_C5,Q},{N_G5,Q},{N_G5,Q},{N_A5,Q},{N_A5,Q},{N_G5,2*Q},
  {N_F5,Q},{N_F5,Q},{N_E5,Q},{N_E5,Q},{N_D5,Q},{N_D5,Q},{N_C5,2*Q},
  {N_G5,Q},{N_G5,Q},{N_F5,Q},{N_F5,Q},{N_E5,Q},{N_E5,Q},{N_D5,2*Q},
  {N_G5,Q},{N_G5,Q},{N_F5,Q},{N_F5,Q},{N_E5,Q},{N_E5,Q},{N_D5,2*Q},
  {N_C5,Q},{N_C5,Q},{N_G5,Q},{N_G5,Q},{N_A5,Q},{N_A5,Q},{N_G5,2*Q},
  {N_F5,Q},{N_F5,Q},{N_E5,Q},{N_E5,Q},{N_D5,Q},{N_D5,Q},{N_C5,2*Q}};
const Note T_ODE[] = {
  {N_E5,Q},{N_E5,Q},{N_F5,Q},{N_G5,Q},{N_G5,Q},{N_F5,Q},{N_E5,Q},{N_D5,Q},
  {N_C5,Q},{N_C5,Q},{N_D5,Q},{N_E5,Q},{N_E5,Q*3/2},{N_D5,Q/2},{N_D5,2*Q},
  {N_E5,Q},{N_E5,Q},{N_F5,Q},{N_G5,Q},{N_G5,Q},{N_F5,Q},{N_E5,Q},{N_D5,Q},
  {N_C5,Q},{N_C5,Q},{N_D5,Q},{N_E5,Q},{N_D5,Q*3/2},{N_C5,Q/2},{N_C5,2*Q}};
const Note T_BIRTHDAY[] = {
  {N_G4,Q*3/4},{N_G4,Q/4},{N_A4,Q},{N_G4,Q},{N_C5,Q},{N_B4,2*Q},
  {N_G4,Q*3/4},{N_G4,Q/4},{N_A4,Q},{N_G4,Q},{N_D5,Q},{N_C5,2*Q},
  {N_G4,Q*3/4},{N_G4,Q/4},{N_G5,Q},{N_E5,Q},{N_C5,Q},{N_B4,Q},{N_A4,2*Q},
  {N_F5,Q*3/4},{N_F5,Q/4},{N_E5,Q},{N_C5,Q},{N_D5,Q},{N_C5,2*Q}};
const Note T_JINGLE[] = {
  {N_E5,Q},{N_E5,Q},{N_E5,2*Q},{N_E5,Q},{N_E5,Q},{N_E5,2*Q},
  {N_E5,Q},{N_G5,Q},{N_C5,Q*3/2},{N_D5,Q/2},{N_E5,4*Q},
  {N_F5,Q},{N_F5,Q},{N_F5,Q*3/2},{N_F5,Q/2},{N_F5,Q},{N_E5,Q},{N_E5,Q},{N_E5,Q/2},{N_E5,Q/2},
  {N_E5,Q},{N_D5,Q},{N_D5,Q},{N_E5,Q},{N_D5,2*Q},{N_G5,2*Q},
  {N_E5,Q},{N_E5,Q},{N_E5,2*Q},{N_E5,Q},{N_E5,Q},{N_E5,2*Q},
  {N_E5,Q},{N_G5,Q},{N_C5,Q*3/2},{N_D5,Q/2},{N_E5,4*Q},
  {N_F5,Q},{N_F5,Q},{N_F5,Q*3/2},{N_F5,Q/2},{N_F5,Q},{N_E5,Q},{N_E5,Q},{N_E5,Q/2},{N_E5,Q/2},
  {N_G5,Q},{N_G5,Q},{N_F5,Q},{N_D5,Q},{N_C5,4*Q}};
#define E8 200
const Note T_ELISE[] = {
  {N_E5,E8},{N_DS5,E8},{N_E5,E8},{N_DS5,E8},{N_E5,E8},{N_B4,E8},{N_D5,E8},{N_C5,E8},{N_A4,2*E8},
  {0,E8},{N_C4,E8},{N_E4,E8},{N_A4,E8},{N_B4,2*E8},{0,E8},{N_E4,E8},{N_GS4,E8},{N_B4,E8},{N_C5,2*E8},
  {0,E8},{N_E4,E8},{N_E5,E8},{N_DS5,E8},{N_E5,E8},{N_DS5,E8},{N_E5,E8},{N_B4,E8},{N_D5,E8},{N_C5,E8},
  {N_A4,2*E8},{0,E8},{N_C4,E8},{N_E4,E8},{N_A4,E8},{N_B4,2*E8},{0,E8},{N_E4,E8},{N_C5,E8},{N_B4,E8},{N_A4,4*E8}};
const Note T_MARY[] = {
  {N_E5,Q},{N_D5,Q},{N_C5,Q},{N_D5,Q},{N_E5,Q},{N_E5,Q},{N_E5,2*Q},
  {N_D5,Q},{N_D5,Q},{N_D5,2*Q},{N_E5,Q},{N_G5,Q},{N_G5,2*Q},
  {N_E5,Q},{N_D5,Q},{N_C5,Q},{N_D5,Q},{N_E5,Q},{N_E5,Q},{N_E5,Q},{N_E5,Q},
  {N_D5,Q},{N_D5,Q},{N_E5,Q},{N_D5,Q},{N_C5,4*Q}};
const Note T_RING_ALARM[] = {
  {N_C5,120},{N_E5,120},{N_G5,120},{N_C6,240},{0,120},{N_G5,120},{N_C6,360},{0,500}};
const Note T_RING_TIMER[] = {
  {N_A5,150},{0,100},{N_A5,150},{0,100},{N_A5,150},{0,600}};

#define T(title, id, a) {title, id, a, (uint16_t)(sizeof(a) / sizeof(a[0]))}

namespace tunes {
const Tune LIST[COUNT] = {
    T("Twinkle Twinkle", "twinkle", T_TWINKLE),     T("Ode to Joy", "ode_to_joy", T_ODE),
    T("Happy Birthday", "happy_birthday", T_BIRTHDAY), T("Jingle Bells", "jingle_bells", T_JINGLE),
    T("Fur Elise", "fur_elise", T_ELISE),           T("Mary's Lamb", "mary_lamb", T_MARY)};
const Tune RING_ALARM = T("Alarm", "alarm", T_RING_ALARM);
const Tune RING_TIMER = T("Timer", "timer", T_RING_TIMER);
}  // namespace tunes
