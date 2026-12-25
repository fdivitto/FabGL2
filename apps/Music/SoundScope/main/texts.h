/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2026 Fabrizio Di Vittorio.
  All rights reserved.


* Please contact fdivitto2013@gmail.com if you need a commercial license.


* This library and related software is available under GPL v3.

  FabGL is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  FabGL is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with FabGL.  If not, see <http://www.gnu.org/licenses/>.
 */


// Texts of the user interface in the four languages (UTF-8)

#pragma once


static constexpr int LANGUAGES = 4;

static char const * const LanguageNames[LANGUAGES] = { "EN", "IT", "FR", "ES" };


enum class T {
  TabSpectrum, TabTuner, TabWave, TabOptions,
  NoMicrophone, Hold, PlayANote, Peak,
  Bars, Line, Both, Sonogram, Cascade, Harmonics,
  Synth, Guitar, Bass,
  Scope, Envelope, Phase,
  Language, Notes, Microphone, Response, Resolution, Octave, Weighting, PeakHold, Range, Scale,
  On, Off, Auto, Drift,
  Count
};


static char const * const Texts[(int) T::Count][LANGUAGES] = {
  { "Spectrum",       "Spettro",          "Spectre",          "Espectro"         },
  { "Tuner",          "Accordatore",      "Accordeur",        "Afinador"         },
  { "Waveform",       "Forma d'onda",     "Forme d'onde",     "Forma de onda"    },
  { "Options",        "Opzioni",          "Options",          "Opciones"         },

  { "No microphone",  "Nessun microfono", "Aucun microphone", "Sin micrófono"    },
  { "Hold",           "Ferma",            "Figer",            "Congelar"         },
  { "Play a note",    "Suona una nota",   "Jouez une note",   "Toca una nota"    },
  { "Peak",           "Picco",            "Pic",              "Pico"             },

  { "Bars",           "Barre",            "Barres",           "Barras"           },
  { "Line",           "Linea",            "Ligne",            "Línea"            },
  { "Both",           "Insieme",          "Les deux",         "Ambos"            },
  { "Sonogram",       "Sonogr.",          "Sonogr.",          "Sonogr."          },
  { "Cascade",        "Cascata",          "Cascade",          "Cascada"          },
  { "Harmonics",      "Armoniche",        "Harmon.",          "Armónicos"        },

  { "Synth",          "Synth",            "Synthé",           "Sinte"            },
  { "Guitar",         "Chitarra",         "Guitare",          "Guitarra"         },
  { "Bass",           "Basso",            "Basse",            "Bajo"             },

  { "Scope",          "Onda",             "Onde",             "Onda"             },
  { "Envelope",       "Inviluppo",        "Enveloppe",        "Envolvente"       },
  { "Phase",          "Fase",             "Phase",            "Fase"             },

  { "Language",       "Lingua",           "Langue",           "Idioma"           },
  { "Notes",          "Note",             "Notes",            "Notas"            },
  { "Microphone",     "Microfono",        "Microphone",       "Micrófono"        },
  { "Response",       "Risposta",         "Réponse",          "Respuesta"        },
  { "Resolution",     "Risoluzione",      "Résolution",       "Resolución"       },
  { "Bars/octave",    "Barre/ottava",     "Barres/octave",    "Barras/octava"    },
  { "Weighting",      "Ponderazione",     "Pondération",      "Ponderación"      },
  { "Peak hold",      "Tieni i picchi",   "Tenue des pics",   "Retener picos"    },
  { "Range",          "Estensione",       "Étendue",          "Rango"            },
  { "Top level",      "Livello alto",     "Niveau haut",      "Nivel superior"   },
  { "On",             "Sì",               "Oui",              "Sí"               },
  { "Off",            "No",               "Non",              "No"               },
  { "Auto",           "Auto",             "Auto",             "Auto"             },
  { "Drift",          "Deriva",           "Dérive",           "Deriva"           },
};
