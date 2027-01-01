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


enum class Language { English, Italian, French, Spanish };

static constexpr int LANGUAGES = 4;

static char const * const LanguageNames[LANGUAGES] = { "English", "Italiano", "Français", "Español" };


enum class T {
  TabLive, TabRecord, TabSongs, TabOptions,
  PlayAChord, NoMicrophone, Listening,
  Tempo, Meter, Tap, CountIn, Metronome,
  Play, Stop, Save, Export, Delete, New, Cancel, DeleteSong, LoseSong,
  Saved, SaveError, Exporting, Exported, NoSDCard, ExportError, NoSongs, NoChords,
  SongName, Bars, Bar,
  Language, Source, Instrument, WholeSong, Notes, Chords, Complete, Simplified, FollowKey, Symbols, Sensitivity,
  GetReady,
  Count
};


static char const * const Texts[(int) T::Count][LANGUAGES] = {
  { "Live",                    "Ascolta",                    "Écoute",                     "Escuchar"                 },
  { "Record",                  "Registra",                   "Enregistrer",                "Grabar"                   },
  { "Songs",                   "Brani",                      "Morceaux",                   "Canciones"                },
  { "Options",                 "Opzioni",                    "Options",                    "Opciones"                 },

  { "Play a chord",            "Suona un accordo",           "Jouez un accord",            "Toca un acorde"           },
  { "No microphone",           "Nessun microfono",           "Aucun microphone",           "Sin micrófono"            },
  { "Listening",               "In ascolto",                 "À l'écoute",                 "Escuchando"               },

  { "Tempo",                   "Tempo",                      "Tempo",                      "Tempo"                    },
  { "Time signature",          "Metrica",                    "Mesure",                     "Compás"                   },
  { "Tap",                     "Batti",                      "Tapez",                      "Marcar"                   },
  { "Count-in",                "Battuta d'attesa",           "Décompte",                   "Cuenta previa"            },
  { "Metronome",               "Metronomo",                  "Métronome",                  "Metrónomo"                },

  { "Play",                    "Play",                       "Play",                       "Play"                     },
  { "Stop",                    "Stop",                       "Stop",                       "Stop"                     },
  { "Save",                    "Salva",                      "Sauver",                     "Guardar"                  },
  { "Export",                  "Esporta",                    "Exporter",                   "Exportar"                 },
  { "Delete",                  "Elimina",                    "Supprimer",                  "Eliminar"                 },
  { "New",                     "Nuovo",                      "Nouveau",                    "Nuevo"                    },
  { "Cancel",                  "Annulla",                    "Annuler",                    "Cancelar"                 },
  { "Delete this song?",       "Eliminare questo brano?",    "Supprimer ce morceau ?",     "¿Eliminar esta canción?"  },
  { "This recording has not been saved.", "Questa registrazione non è stata salvata.", "Cet enregistrement n'a pas été sauvé.", "Esta grabación no se ha guardado." },

  { "Saved",                   "Salvato",                    "Enregistré",                 "Guardada"                 },
  { "Unable to save",          "Impossibile salvare",        "Échec de l'enregistrement",  "No se pudo guardar"       },
  { "Exporting...",            "Esportazione...",            "Exportation...",             "Exportando..."            },
  { "Exported to the SD card", "Esportato sulla scheda SD",  "Exporté sur la carte SD",    "Exportada a la tarjeta SD"},
  { "No SD card",              "Nessuna scheda SD",          "Aucune carte SD",            "Sin tarjeta SD"           },
  { "Unable to write the SD card", "Impossibile scrivere sulla scheda SD", "Échec d'écriture sur la carte SD", "No se pudo escribir la tarjeta SD" },
  { "No songs yet",            "Ancora nessun brano",        "Aucun morceau",              "Aún no hay canciones"     },
  { "No chords recognized",    "Nessun accordo riconosciuto","Aucun accord reconnu",       "Ningún acorde reconocido" },

  { "Song",                    "Brano",                      "Morceau",                    "Canción"                  },
  { "bars",                    "battute",                    "mesures",                    "compases"                 },
  { "Bar",                     "Battuta",                    "Mesure",                     "Compás"                   },

  { "Language",                "Lingua",                     "Langue",                     "Idioma"                   },
  { "Source",                  "Sorgente",                   "Source",                     "Fuente"                   },
  { "Instrument",              "Strumento",                  "Instrument",                 "Instrumento"              },
  { "Song",                    "Brano",                      "Chanson",                    "Canción"                  },
  { "Notes",                   "Note",                       "Notes",                      "Notas"                    },
  { "Chords",                  "Accordi",                    "Accords",                    "Acordes"                  },
  { "Complete",                "Completi",                   "Complets",                   "Completos"                },
  { "Simplified",              "Semplificati",               "Simplifiés",                 "Simplificados"            },
  { "Follow the key",          "Segui la tonalità",          "Suivre la tonalité",         "Seguir la tonalidad"      },
  { "Symbols",                 "Sigle",                      "Symboles",                   "Símbolos"                 },
  { "Sensitivity",             "Sensibilità",                "Sensibilité",                "Sensibilidad"             },
  { "Get ready",               "Preparati",                  "Préparez-vous",              "Prepárate"                },
};
