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

#include <string.h>

#include <string>

#include "song.h"


void Song::add(int beat, Chord const & chord)
{
  if (beat < 0)
    beat = 0;
  while (!chords.empty() && chords.back().beat >= beat)
    chords.pop_back();
  if ((!chords.empty() && chords.back().chord == chord) || (int) chords.size() >= MAXCHORDS)
    return;
  chords.push_back({ beat, chord });
}


Chord const * Song::at(int beat) const
{
  for (auto & c : chords) {
    if (c.beat == beat)
      return &c.chord;
    if (c.beat > beat)
      break;
  }
  return nullptr;
}


int Song::countInBar(int bar) const
{
  int n = 0;
  for (auto & c : chords)
    if (c.beat / beatsPerBar() == bar)
      ++n;
  return n;
}


bool Song::hasChordBefore(int bar) const
{
  return !chords.empty() && chords.front().beat < bar * beatsPerBar();
}


void Song::close(int lastBeat)
{
  if (chords.empty()) {
    bars = 0;
    return;
  }
  bars = lastBeat >= 0 ? lastBeat / beatsPerBar() + 1 : 1;
  // the player usually stops the metronome one or two beats after the last bar
  int lastChordBar = chords.back().beat / beatsPerBar();
  if (bars - 1 > lastChordBar && lastBeat % beatsPerBar() < (beatsPerBar() + 1) / 2)
    --bars;
  if (bars < lastChordBar + 1)
    bars = lastChordBar + 1;
}


Song Song::simplified() const
{
  Song r = *this;
  r.chords.clear();
  for (auto & c : chords)
    r.add(c.beat, ChordRecognizer::simplify(c.chord));
  return r;
}


bool Song::write(FILE * file) const
{
  fprintf(file, "ChordFinder 1\nbpm %d\nmeter %d/%d\nbars %d\n", bpm, Meters[meter].beats, Meters[meter].unit, bars);
  for (auto & c : chords) {
    char name[32];
    ChordRecognizer::format(c.chord, name, sizeof(name));
    // the name is only a comment
    fprintf(file, "chord %d %d %d %d %s\n", c.beat, c.chord.root, (int) c.chord.type, c.chord.bass, name);
  }
  return !ferror(file);
}


bool Song::read(FILE * file)
{
  clear();
  char line[96];
  if (!fgets(line, sizeof(line), file) || strncmp(line, "ChordFinder 1", 13) != 0)
    return false;
  while (fgets(line, sizeof(line), file)) {
    int a, b, c, d;
    if (sscanf(line, "bpm %d", &a) == 1)
      bpm = a < 30 ? 30 : (a > 300 ? 300 : a);
    else if (sscanf(line, "meter %d/%d", &a, &b) == 2) {
      for (int i = 0; i < MetersCount; ++i)
        if (Meters[i].beats == a && Meters[i].unit == b)
          meter = i;
    } else if (sscanf(line, "bars %d", &a) == 1)
      bars = a < 0 ? 0 : (a > 9999 ? 9999 : a);
    else if (sscanf(line, "chord %d %d %d %d", &a, &b, &c, &d) == 4) {
      if (a >= 0 && b >= 0 && b < 12 && c >= 0 && c < (int) ChordType::Count && d >= 0 && d < 12 && (int) chords.size() < MAXCHORDS) {
        Chord chord;
        chord.root = b;
        chord.type = (ChordType) c;
        chord.bass = d;
        chords.push_back({ a, chord });
      }
    }
  }
  return true;
}


// Chord grid:
//   | DOmaj7 . . .        | LAm7 . RE7 .        |
// ChordStyle::Text only: the other symbols are not ASCII characters
void Song::writeText(FILE * file, char const * title, bool italian) const
{
  int beats = beatsPerBar();
  fprintf(file, "%s\n%d/%d  %d BPM\n\n", title, beats, Meters[meter].unit, bpm);
  for (int bar = 0; bar < bars; ++bar) {
    std::string cell;
    for (int b = 0; b < beats; ++b)
      if (auto c = at(bar * beats + b)) {
        char name[32];
        ChordRecognizer::format(*c, name, sizeof(name), italian, ChordStyle::Text);
        cell += name;
        cell += ' ';
      } else if (countInBar(bar) > 0)
        cell += ". ";
    if (cell.empty())
      cell = hasChordBefore(bar) ? "% " : "- ";
    while (cell.size() < 20)
      cell += ' ';
    fprintf(file, "| %s", cell.c_str());
    if (bar % 4 == 3 || bar == bars - 1)
      fprintf(file, "|\n");
  }
}


// MusicXML <kind> of each quality and the degrees to add to it (value, alteration)
struct XMLKind {
  char const * kind;
  int8_t       degrees[3][2] = {};
};

static const XMLKind XMLKinds[(int) ChordType::Count] = {
  { "major" }, { "minor" }, { "diminished" }, { "augmented" }, { "suspended-second" }, { "suspended-fourth" }, { "power" },
  { "major-sixth" }, { "minor-sixth" }, { "major-sixth", { { 9, 0 } } }, { "minor-sixth", { { 9, 0 } } },
  { "dominant" }, { "major-seventh" }, { "minor-seventh" }, { "major-minor" }, { "half-diminished" }, { "diminished-seventh" },
  { "augmented-seventh" }, { "major-seventh", { { 5, 1 } } }, { "dominant", { { 5, -1 } } }, { "suspended-fourth", { { 7, -1 } } },
  { "major", { { 9, 0 } } }, { "minor", { { 9, 0 } } },
  { "dominant-ninth" }, { "major-ninth" }, { "minor-ninth" }, { "suspended-fourth", { { 7, -1 }, { 9, 0 } } },
  { "dominant", { { 9, -1 } } }, { "dominant", { { 9, 1 } } }, { "dominant", { { 11, 1 } } }, { "major-seventh", { { 11, 1 } } },
  { "dominant", { { 9, -1 }, { 13, -1 } } }, { "dominant", { { 9, 1 }, { 13, -1 } } }, { "dominant", { { 9, -1 }, { 13, 0 } } },
  { "minor-11th" }, { "dominant-13th" },
};


static void writeXMLNote(FILE * file, char const * tag, int pitchClass, bool flats)
{
  auto name  = ChordRecognizer::noteName(pitchClass, false, flats);
  int  alter = name[1] == 'b' ? -1 : (name[1] == '#' ? 1 : 0);
  fprintf(file, "<%s><%s-step>%c</%s-step>", tag, tag, name[0], tag);
  if (alter)
    fprintf(file, "<%s-alter>%d</%s-alter>", tag, alter, tag);
  fprintf(file, "</%s>", tag);
}


static std::string escapeXML(char const * s)
{
  std::string r;
  for (; *s; ++s)
    switch (*s) {
      case '&': r += "&amp;"; break;
      case '<': r += "&lt;"; break;
      case '>': r += "&gt;"; break;
      default:  r += *s; break;
    }
  return r;
}


// lead sheet with one rhythm slash per beat: MuseScore, Finale, Sibelius, Dorico...
void Song::writeMusicXML(FILE * file, char const * title) const
{
  int beats = beatsPerBar();
  int unit  = Meters[meter].unit;
  fprintf(file,
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE score-partwise PUBLIC \"-//Recordare//DTD MusicXML 3.1 Partwise//EN\" \"http://www.musicxml.org/dtds/partwise.dtd\">\n"
    "<score-partwise version=\"3.1\">\n"
    "<work><work-title>%s</work-title></work>\n"
    "<identification><encoding><software>FabGL ChordFinder</software></encoding></identification>\n"
    "<part-list><score-part id=\"P1\"><part-name>Chords</part-name></score-part></part-list>\n"
    "<part id=\"P1\">\n", escapeXML(title).c_str());
  for (int bar = 0; bar < bars; ++bar) {
    fprintf(file, "<measure number=\"%d\">\n", bar + 1);
    if (bar > 0 && bar % 4 == 0)
      fprintf(file, "<print new-system=\"yes\"/>\n");
    if (bar == 0)
      fprintf(file,
        "<attributes><divisions>%d</divisions><key><fifths>0</fifths></key><time><beats>%d</beats><beat-type>%d</beat-type></time>"
        "<clef><sign>G</sign><line>2</line></clef></attributes>\n"
        "<direction placement=\"above\"><direction-type><metronome><beat-unit>%s</beat-unit><per-minute>%d</per-minute></metronome></direction-type>"
        "<sound tempo=\"%d\"/></direction>\n",
        unit / 4, beats, unit, unit == 4 ? "quarter" : "eighth", bpm, unit == 4 ? bpm : bpm / 2);
    for (int b = 0; b < beats; ++b) {
      if (auto c = at(bar * beats + b)) {
        bool   flats = ChordRecognizer::usesFlats(*c);
        auto & kind  = XMLKinds[(int) c->type];
        fprintf(file, "<harmony print-frame=\"no\">");
        writeXMLNote(file, "root", c->root, flats);
        fprintf(file, "<kind text=\"%s\">%s</kind>", ChordRecognizer::suffix(c->type), kind.kind);
        if (c->bass != c->root)
          writeXMLNote(file, "bass", c->bass, flats);
        for (auto & d : kind.degrees)
          if (d[0])
            fprintf(file, "<degree print-object=\"no\"><degree-value>%d</degree-value><degree-alter>%d</degree-alter><degree-type>%s</degree-type></degree>",
                    d[0], d[1], d[0] == 5 ? "alter" : "add");
        fprintf(file, "</harmony>\n");
      }
      fprintf(file, "<note><pitch><step>B</step><octave>4</octave></pitch><duration>1</duration><type>%s</type><stem>none</stem><notehead>slash</notehead></note>\n",
              unit == 4 ? "quarter" : "eighth");
    }
    if (bar == bars - 1)
      fprintf(file, "<barline location=\"right\"><bar-style>light-heavy</bar-style></barline>\n");
    fprintf(file, "</measure>\n");
  }
  fprintf(file, "</part>\n</score-partwise>\n");
}


// widths of the characters of Helvetica Bold used by the chord names (1/1000 of the size)
static int pdfWidth(char const * s)
{
  int w = 0;
  for (; *s; ++s)
    switch (*s) {
      case 'I': case '/': case ',': case 'j': w += 278; break;
      case '(': case ')':           w += 333; break;
      case 'M':                     w += 833; break;
      case 'm':                     w += 889; break;
      case 'A': case 'B': case 'C': case 'D': case 'R': w += 722; break;
      case 'O': case 'G':           w += 778; break;
      case 'E': case 'S':           w += 667; break;
      case 'F': case 'L': case 'b': case 'd': case 'u': case 'g': w += 611; break;
      case '+':                     w += 584; break;
      default:                      w += 556; break;
    }
  return w;
}


// UTF-8 -> text of a PDF string with WinAnsiEncoding
static std::string pdfText(char const * s)
{
  std::string r;
  while (*s) {
    uint8_t c = *s++;
    if (c >= 0xC0 && c < 0xE0 && *s)
      c = ((c & 0x03) << 6) | (*s++ & 0x3F);
    else if (c >= 0x80)
      continue;
    char buf[8];
    if (c == '(' || c == ')' || c == '\\' || c >= 0x80)
      snprintf(buf, sizeof(buf), "\\%03o", c);
    else
      snprintf(buf, sizeof(buf), "%c", c);
    r += buf;
  }
  return r;
}


// chord chart on A4 pages, four bars per line
void Song::writePDF(FILE * file, char const * title, bool italian) const
{
  constexpr int LEFT = 50, WIDTH = 495, TOP = 740, LINE = 62, LINESPERPAGE = 11, BARH = 34;
  int beats = beatsPerBar();
  int lines = (bars + 3) / 4;
  int pages = lines > 0 ? (lines + LINESPERPAGE - 1) / LINESPERPAGE : 1;

  std::vector<long> offsets;
  long pos = 0;
  auto out = [&](std::string const & s) { fwrite(s.data(), 1, s.size(), file); pos += s.size(); };
  auto object = [&](std::string const & body) {
    offsets.push_back(pos);
    out(std::to_string(offsets.size()) + " 0 obj\n" + body + "\nendobj\n");
  };

  // objects: 1 catalog, 2 pages, 3-4 fonts, then page + content of every page
  out("%PDF-1.4\n");
  object("<< /Type /Catalog /Pages 2 0 R >>");
  std::string kids;
  for (int p = 0; p < pages; ++p)
    kids += std::to_string(5 + 2 * p) + " 0 R ";
  object("<< /Type /Pages /Kids [ " + kids + "] /Count " + std::to_string(pages) + " >>");
  object("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");
  object("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>");

  for (int p = 0; p < pages; ++p) {
    std::string c;
    char buf[160];
    auto line = [&](float x1, float y1, float x2, float y2, float w) {
      snprintf(buf, sizeof(buf), "%.1f w %.1f %.1f m %.1f %.1f l S\n", w, x1, y1, x2, y2);
      c += buf;
    };
    auto text = [&](float x, float y, float size, bool bold, std::string const & s) {
      snprintf(buf, sizeof(buf), "BT /%s %.1f Tf %.1f %.1f Td (", bold ? "F2" : "F1", size, x, y);
      c += buf + s + ") Tj ET\n";
    };
    if (p == 0) {
      text(LEFT, TOP + 40, 22, true, pdfText(title));
      snprintf(buf, sizeof(buf), "%d/%d   %d BPM", beats, Meters[meter].unit, bpm);
      text(LEFT, TOP + 18, 11, false, buf);
    }
    for (int l = 0; l < LINESPERPAGE; ++l) {
      int first = (p * LINESPERPAGE + l) * 4;
      if (first >= bars)
        break;
      float y = TOP - 30 - l * LINE;
      line(LEFT, y, LEFT, y + BARH, 1.2f);
      snprintf(buf, sizeof(buf), "%d", first + 1);
      text(LEFT - 18, y + BARH - 6, 7, false, buf);
      for (int b = 0; b < 4 && first + b < bars; ++b) {
        int   bar  = first + b;
        float w    = WIDTH / 4.0f;
        float x    = LEFT + b * w;
        int   count = countInBar(bar);
        if (count == 0 && hasChordBefore(bar)) {
          // repeat sign
          float cx = x + w / 2, cy = y + BARH / 2;
          line(cx - 6, cy - 7, cx + 6, cy + 7, 2.2f);
          line(cx - 7, cy + 4, cx - 5, cy + 4, 2.5f);
          line(cx + 5, cy - 4, cx + 7, cy - 4, 2.5f);
        }
        // every chord at its beat, reduced when it would touch the next one
        for (int i = 0; i < beats; ++i)
          if (auto chord = at(bar * beats + i)) {
            int next = i + 1;
            while (next < beats && !at(bar * beats + next))
              ++next;
            char name[32];
            ChordRecognizer::format(*chord, name, sizeof(name), italian, ChordStyle::Text);
            float room = (next - i) * (w - 8) / beats - 3;
            float size = room * 1000.0f / pdfWidth(name);
            text(x + 6 + i * (w - 8) / beats, y + 11, size > 17 ? 17 : size, true, pdfText(name));
          }
        if (bar == bars - 1) {
          line(x + w - 5, y, x + w - 5, y + BARH, 1.2f);
          line(x + w - 1, y, x + w - 1, y + BARH, 3.5f);
        } else
          line(x + w, y, x + w, y + BARH, 1.2f);
      }
    }
    object("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> /Contents " +
           std::to_string(6 + 2 * p) + " 0 R >>");
    object("<< /Length " + std::to_string(c.size()) + " >>\nstream\n" + c + "endstream");
  }

  long xref = pos;
  char buf[64];
  out("xref\n0 " + std::to_string(offsets.size() + 1) + "\n0000000000 65535 f \n");
  for (auto o : offsets) {
    snprintf(buf, sizeof(buf), "%010ld 00000 n \n", o);
    out(buf);
  }
  out("trailer\n<< /Size " + std::to_string(offsets.size() + 1) + " /Root 1 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n");
}
