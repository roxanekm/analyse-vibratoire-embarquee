#pragma once
#ifndef NB_FENETRES
// Une heure de relecture pour 320 ms par fenêtre
#define NB_FENETRES 11250
#endif
constexpr int totalFrames = NB_FENETRES;
static_assert(totalFrames >= 1 && totalFrames <= 270000);
