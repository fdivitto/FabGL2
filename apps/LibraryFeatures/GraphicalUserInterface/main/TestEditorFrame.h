#pragma once

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>


/* Text editing controls:

  - uiMenuBar: File (New, Open..., Save As... with uiApp::fileDialog()), Edit (clipboard, undo, Go to Line... with
    uiApp::inputBox()), View (check marks), Help. ALT + letter or F10 open the menus
  - uiCodeEditor: source code with line numbers and syntax coloring (the highlighter below, for C)
  - uiSplitter: drag it to resize the output pane
  - uiCodeEditor (read only, no horizontal scroll bar) as output pane: a log of the commands
*/


static char const * SampleSource =
  "// FabGL - Graphical User Interface\n"
  "#include \"fabgl.h\"\n"
  "\n"
  "fabgl::VGA16Controller DisplayController;\n"
  "\n"
  "// uiCodeEditor: line numbers, selection,\n"
  "// clipboard, undo/redo, auto-indent\n"
  "struct MyApp : public uiApp {\n"
  "  void init() {\n"
  "    auto frame = new uiFrame(rootWindow(), \"Hello\", Point(20, 20), Size(200, 100));\n"
  "    for (int i = 0; i < 10; ++i)\n"
  "      printf(\"Line %d\\n\", i);\n"
  "    if (frame->state().visible)\n"
  "      showWindow(frame, true);\n"
  "  }\n"
  "};\n"
  "\n"
  "extern \"C\" void app_main()\n"
  "{\n"
  "  DisplayController.begin();\n"
  "  DisplayController.setResolution(VGA_640x480_60Hz);\n"
  "  MyApp().run(&DisplayController);\n"
  "}\n";


struct TestEditorFrame : public uiFrame {

  static constexpr int MenuBarHeight = 22;
  static constexpr int SplitterSize  = 6;
  static constexpr int StatusHeight  = 18;
  static constexpr int MinEditorH    = 60;
  static constexpr int MinOutputH    = 24;

  enum {
    CMD_NEW, CMD_OPEN, CMD_SAVEAS, CMD_CLOSE,
    CMD_UNDO, CMD_REDO, CMD_CUT, CMD_COPY, CMD_PASTE, CMD_SELECTALL, CMD_GOTO,
    CMD_LINENUMBERS, CMD_OUTPUT, CMD_BLOCKCARET,
    CMD_ABOUT,
  };

  uiMenuBar *    menuBar;
  uiCodeEditor * editor;
  uiSplitter *   splitter;
  uiCodeEditor * output;
  uiLabel *      status;

  int  outputH;         // height of the output pane
  int  dragStartH;      // outputH when the splitter drag started
  char dir[128];        // directory of the file dialog
  char fileName[64];

  TestEditorFrame(uiFrame * parent)
    : uiFrame(parent, "Editor", Point(30, 18), Size(580, 400), false, uiThemeStyle::Frame),
      outputH(70)
  {
    strcpy(dir, "/");
    strcpy(fileName, "");

    Point p = clientPos();
    int   w = clientSize().width;

    // menu bar
    menuBar = new uiMenuBar(this, p, Size(w, MenuBarHeight), true, uiThemeStyle::MenuBar);
    menuBar->anchors().right = true;
    int file = menuBar->addMenu("&File");
    menuBar->addItem(file, CMD_NEW,    "&New");
    menuBar->addItem(file, CMD_OPEN,   "&Open...",    "Ctrl+O");
    menuBar->addItem(file, CMD_SAVEAS, "Save &As...");
    menuBar->addSeparator(file);
    menuBar->addItem(file, CMD_CLOSE,  "&Close");
    int edit = menuBar->addMenu("&Edit");
    menuBar->addItem(edit, CMD_UNDO,      "&Undo",       "Ctrl+Z");
    menuBar->addItem(edit, CMD_REDO,      "&Redo",       "Ctrl+Y");
    menuBar->addSeparator(edit);
    menuBar->addItem(edit, CMD_CUT,       "Cu&t",        "Ctrl+X");
    menuBar->addItem(edit, CMD_COPY,      "&Copy",       "Ctrl+C");
    menuBar->addItem(edit, CMD_PASTE,     "&Paste",      "Ctrl+V");
    menuBar->addItem(edit, CMD_SELECTALL, "Select &All", "Ctrl+A");
    menuBar->addSeparator(edit);
    menuBar->addItem(edit, CMD_GOTO,      "&Go to Line...", "Ctrl+G");
    int view = menuBar->addMenu("&View");
    menuBar->addItem(view, CMD_LINENUMBERS, "&Line Numbers");
    menuBar->addItem(view, CMD_OUTPUT,      "&Output Pane");
    menuBar->addItem(view, CMD_BLOCKCARET,  "&Block Cursor");
    int help = menuBar->addMenu("&Help");
    menuBar->addItem(help, CMD_ABOUT, "&About");
    menuBar->onOpen = [&](int menu) {
      menuBar->setItemEnabled(CMD_CUT,  editor->hasSelection());
      menuBar->setItemEnabled(CMD_COPY, editor->hasSelection());
      menuBar->setItemChecked(CMD_LINENUMBERS, editor->codeEditorProps().showLineNumbers);
      menuBar->setItemChecked(CMD_OUTPUT,      output->state().visible);
      menuBar->setItemChecked(CMD_BLOCKCARET,  editor->codeEditorProps().caretShape == uiCaretShape::Block);
    };
    menuBar->onSelect = [&](int id) { command(id); };

    // code editor: grows with the frame
    editor = new uiCodeEditor(this, SampleSource, Point(p.X, p.Y + MenuBarHeight), Size(w, 10), true, uiThemeStyle::CodeEditor);
    editor->anchors().right  = true;
    editor->anchors().bottom = true;
    editor->onHighlight  = [&](char const * line, int length, uint8_t * classes) { highlightC(line, length, classes); };
    editor->onCursorMove = [&]() { updateStatus(); };
    editor->onChange     = [&]() { updateStatus(); };

    // splitter, output pane and status line follow the bottom border
    splitter = new uiSplitter(this, uiOrientation::Horizontal, Point(p.X, 0), Size(w, SplitterSize), true, uiThemeStyle::Splitter);
    splitter->onMoveBegin = [&]() {
      dragStartH = outputH;
      splitter->setLimits(dragStartH - (outputH + editor->size().height - MinEditorH), dragStartH - MinOutputH);
    };
    splitter->onMove = [&](int delta) {
      outputH = dragStartH - delta;
      layout();
    };

    output = new uiCodeEditor(this, "", Point(p.X, 0), Size(w, 10), true, uiThemeStyle::CodeEditor);
    output->codeEditorProps().readOnly        = true;
    output->codeEditorProps().showHScrollBar  = false;
    output->codeEditorProps().showLineNumbers = false;

    status = new uiLabel(this, "", Point(p.X + 4, 0), Size(w - 8 - 16, StatusHeight), true, uiThemeStyle::LabelDim);   // 16: size grip

    for (uiWindow * win : { (uiWindow *) splitter, (uiWindow *) output, (uiWindow *) status }) {
      win->anchors().top    = false;
      win->anchors().bottom = true;
      win->anchors().right  = true;
    }

    layout();
    updateStatus();
    log("Ready. Try the menus (ALT + letter, F10), drag the splitter above this pane.");

    onKeyDown = [&](uiKeyEventInfo const & key) {
      if (menuBar->processKey(key))
        return;
      if (key.CTRL && (key.VK == fabgl::VK_o || key.VK == fabgl::VK_O))
        command(CMD_OPEN);
      else if (key.CTRL && (key.VK == fabgl::VK_g || key.VK == fabgl::VK_G))
        command(CMD_GOTO);
    };
    onShow = [&]() { app()->setFocusedWindow(editor); };
  }

  // positions editor, splitter, output pane and status line inside the client area
  void layout() {
    Point p = clientPos();
    int   w = clientSize().width;
    int   bottom = p.Y + clientSize().height - StatusHeight;
    int   paneH  = output->state().visible ? outputH + SplitterSize : 0;
    int   editorY = p.Y + MenuBarHeight;
    app()->reshapeWindow(editor, Rect(p.X, editorY, p.X + w - 1, bottom - paneH - 1));
    if (output->state().visible) {
      app()->reshapeWindow(splitter, Rect(p.X, bottom - paneH, p.X + w - 1, bottom - paneH + SplitterSize - 1));
      app()->reshapeWindow(output,   Rect(p.X, bottom - outputH, p.X + w - 1, bottom - 1));
    }
    app()->reshapeWindow(status, Rect(p.X + 4, bottom, p.X + w - 1 - 16, bottom + StatusHeight - 1));
  }

  void updateStatus() {
    status->setTextFmt("Ln %d, Col %d   %d lines   %s", editor->cursorLine() + 1, editor->cursorColumn() + 1, editor->lineCount(), fileName[0] ? fileName : "untitled");
    status->update();
  }

  void log(char const * format, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, format);
    vsnprintf(buf, sizeof(buf) - 1, format, ap);
    va_end(ap);
    strcat(buf, "\n");
    output->appendText(buf, 100);
  }

  void command(int id) {
    auto app = this->app();
    switch (id) {
      case CMD_NEW:
        editor->setText("");
        fileName[0] = 0;
        log("New text");
        break;
      case CMD_OPEN:
        openFile();
        break;
      case CMD_SAVEAS:
        saveFile();
        break;
      case CMD_CLOSE:
        app->showWindow(this, false);
        return;
      case CMD_UNDO:      editor->undo();      break;
      case CMD_REDO:      editor->redo();      break;
      case CMD_CUT:       editor->cut();       break;
      case CMD_COPY:      editor->copy();      break;
      case CMD_PASTE:     editor->paste();     break;
      case CMD_SELECTALL: editor->selectAll(); break;
      case CMD_GOTO:
      {
        char buf[8] = "";
        if (app->inputBox("Go to Line", "Line number", buf, sizeof(buf), "Go", "Cancel") == uiMessageBoxResult::ButtonOK && buf[0]) {
          int line = fabgl::iclamp(atoi(buf), 1, editor->lineCount());
          editor->gotoLine(line - 1);
          log("Go to line %d", line);
        }
        break;
      }
      case CMD_LINENUMBERS:
        editor->codeEditorProps().showLineNumbers = !editor->codeEditorProps().showLineNumbers;
        editor->styleChanged();
        break;
      case CMD_BLOCKCARET:
        editor->codeEditorProps().caretShape = editor->codeEditorProps().caretShape == uiCaretShape::Block ? uiCaretShape::VerticalBar : uiCaretShape::Block;
        editor->styleChanged();
        break;
      case CMD_OUTPUT:
      {
        bool show = !output->state().visible;
        app->showWindow(splitter, show);
        app->showWindow(output, show);
        layout();
        break;
      }
      case CMD_ABOUT:
        app->messageBox("About", "uiMenuBar, uiCodeEditor and uiSplitter", "OK", nullptr, nullptr, uiMessageBoxIcon::Info);
        break;
    }
    app->setFocusedWindow(editor);
  }

  bool fileDialog(char const * title, char const * button) {
    Size ss = app()->rootWindow()->size();
    if (app()->fileDialog(title, dir, sizeof(dir), fileName, sizeof(fileName), button, "Cancel", fabgl::imin(300, ss.width - 20), fabgl::imin(300, ss.height - 60)) != uiMessageBoxResult::ButtonOK || !fileName[0])
      return false;
    if (strcmp(dir, "/") == 0) {
      app()->messageBox("Editor", "Select a drive (insert an SD card)", "OK", nullptr, nullptr, uiMessageBoxIcon::Warning);
      fileName[0] = 0;
      return false;
    }
    return true;
  }

  void openFile() {
    if (!fileDialog("Open", "Open"))
      return;
    char path[200];
    snprintf(path, sizeof(path), "%s/%s", dir, fileName);
    constexpr int MaxSize = 16384;
    auto f = fopen(path, "rb");
    char * text = f ? (char *) malloc(MaxSize + 1) : nullptr;
    if (!text) {
      if (f)
        fclose(f);
      log("Unable to open %s", path);
      return;
    }
    int len = fread(text, 1, MaxSize, f);
    fclose(f);
    text[len] = 0;
    editor->setText(text);
    free(text);
    log("Opened %s (%d bytes%s)", path, len, len == MaxSize ? ", first 16 KB" : "");
    updateStatus();
  }

  void saveFile() {
    if (!fileDialog("Save As", "Save"))
      return;
    char path[200];
    snprintf(path, sizeof(path), "%s/%s", dir, fileName);
    char * text = editor->getText();
    auto f = fopen(path, "wb");
    if (f && text) {
      fwrite(text, 1, strlen(text), f);
      log("Saved %s (%d bytes)", path, (int) strlen(text));
    } else
      log("Unable to write %s", path);
    if (f)
      fclose(f);
    free(text);
    updateStatus();
  }

  // classes of the highlighter: indexes of uiCodeEditorStyle::colors (same order of fabgl::BasicHighlight)
  enum { HL_Text, HL_Keyword, HL_Builtin, HL_Number, HL_String, HL_Comment, HL_Operator };

  // minimal C highlighter (one line at a time: the editor highlights only the visible lines, block comments are
  // colored only inside a line)
  static void highlightC(char const * line, int length, uint8_t * classes) {
    static char const * Keywords[] = { "auto", "bool", "break", "case", "char", "const", "continue", "default", "do",
                                       "double", "else", "enum", "extern", "false", "float", "for", "if", "int",
                                       "long", "new", "nullptr", "public", "return", "short", "static", "struct",
                                       "switch", "true", "unsigned", "void", "while" };
    int i = 0;
    while (i < length) {
      char c = line[i];
      int start = i;
      uint8_t cls = HL_Text;
      if (c == '/' && i + 1 < length && line[i + 1] == '*') {
        for (i += 2; i < length && !(line[i] == '*' && i + 1 < length && line[i + 1] == '/'); ++i)
          ;
        i = fabgl::imin(i + 2, length);
        cls = HL_Comment;
      } else if (c == '/' && i + 1 < length && line[i + 1] == '/') {
        i = length;
        cls = HL_Comment;
      } else if (c == '"' || c == '\'') {
        for (++i; i < length && line[i] != c; ++i)
          if (line[i] == '\\')
            ++i;
        i = fabgl::imin(i + 1, length);
        cls = HL_String;
      } else if (c == '#') {
        while (i < length && !isspace((unsigned char) line[i]))
          ++i;
        cls = HL_Builtin;
      } else if (isdigit((unsigned char) c)) {
        while (i < length && isalnum((unsigned char) line[i]))
          ++i;
        cls = HL_Number;
      } else if (isalpha((unsigned char) c) || c == '_') {
        while (i < length && (isalnum((unsigned char) line[i]) || line[i] == '_'))
          ++i;
        for (auto kw : Keywords)
          if ((int) strlen(kw) == i - start && strncmp(kw, line + start, i - start) == 0) {
            cls = HL_Keyword;
            break;
          }
      } else {
        ++i;
        if (strchr("+-*/%=<>!&|^~?:", c))
          cls = HL_Operator;
      }
      memset(classes + start, cls, i - start);
    }
  }

};
