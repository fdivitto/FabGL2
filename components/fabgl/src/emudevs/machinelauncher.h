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


#pragma once


/**
 * @file
 *
 * @brief This file contains fabgl::MachineConf (machine configurations file) and fabgl::MachineLauncher (start
 *        screen of an emulator: list of machines, details, editor, disk image creation).
 */


#include <stdint.h>
#include <stdio.h>

#include "fabui.h"
#include "inputbox.h"
#include "uitheme.h"



namespace fabgl {


class MachineConf;
class MachineLauncherApp;
class MachineConfDialog;



/** \ingroup Enumerations
 * @brief Type of a field of a machine configuration (how the configuration editor shows it)
 */
enum class MachineConfFieldType : uint8_t {
  Text,       /**< Text edit */
  File,       /**< Path of a file relative to the base directory (or a URL), text edit + browse button */
  Choice,     /**< Combo box. MachineConfField::options lists the values */
  Numbers,    /**< Comma separated numbers ("306,4,17"), one small edit for each. MachineConfField::options = count */
};


/**
 * @brief Describes a tag of the machine configurations file
 *
 * The array of fields given to MachineConf defines the tags and the layout of the configuration editor (one row per
 * field, unless sameRow is set). A field without label is loaded and saved but not shown in the editor.
 *
 * Choice options are separated by ';'. Each option is "value=Label" or just "value". A value may have aliases,
 * accepted when loading: "286|80286=80286" (the first one is written when the editor saves).
 */
struct MachineConfField {
  char const *         tag          = nullptr;                    /**< Tag in the file (max 6 characters), for example "fd0" */
  char const *         label        = nullptr;                    /**< Label in the editor, nullptr = not edited */
  MachineConfFieldType type         = MachineConfFieldType::Text; /**< Kind of value */
  char const *         options      = nullptr;                    /**< Choice: the options. Numbers: how many numbers ("3") */
  char const *         defaultValue = nullptr;                    /**< Choice: value used when the tag is missing (nullptr = first option). The editor doesn't add it when selected */
  char const *         aliases      = nullptr;                    /**< Other tag names accepted when loading, separated by '|' (for example "dska") */
  char const *         hint         = nullptr;                    /**< Small text below the row in the editor, nullptr = none */
  int16_t              width        = 0;                          /**< Width of the control in the editor, 0 = rest of the row */
  bool                 sameRow      = false;                      /**< In the editor at the right of the previous field */
};


/** \ingroup Enumerations
 * @brief Where a disk image is (see MachineConf::imageInfo())
 */
enum class MachineImageState : uint8_t {
  None,       /**< No image (drive not used) */
  Ready,      /**< On the storage */
  Download,   /**< A URL, not downloaded yet */
  Resume,     /**< A URL, partially downloaded (the "<name>.part" file exists) */
  Missing,    /**< A local file that doesn't exist */
};


/**
 * @brief State of a disk image of a configuration
 */
struct MachineImageInfo {
  MachineImageState state;   /**< Where the image is */
  int64_t           size;    /**< Bytes on the storage (Ready, Resume), -1 otherwise */
  char              name[128]; /**< File name: the last part of a URL (percent-decoded, see Downloader::fileNameFromURL()), otherwise the path */
  bool              remote;  /**< The value is a URL (http:// or https://) */
};


/**
 * @brief One machine configuration: a line of the configurations file, a list of "tag value" pairs
 *
 * Tags not described by the fields are kept and saved as they are.
 */
class MachineConfItem {

public:

  /** @brief Description of the configuration ("desc" tag), never nullptr */
  char const * desc() const;

  /**
   * @brief Gets the value of a tag
   *
   * @param tag Tag name
   *
   * @return The value, nullptr when the tag is missing (or empty)
   */
  char const * get(char const * tag) const;

  /**
   * @brief Gets the value of a tag as integer
   *
   * @param tag Tag name
   * @param defaultValue Value returned when the tag is missing
   *
   * @return The integer value
   */
  int getInt(char const * tag, int defaultValue = 0) const;

  /**
   * @brief Gets a list of comma separated numbers ("306,4,17")
   *
   * @param tag Tag name
   * @param values Where to store the numbers (missing ones are set to 0)
   * @param count Size of values
   *
   * @return Number of values found
   */
  int getInts(char const * tag, int * values, int count) const;

  /**
   * @brief Gets the index of the option selected by a Choice tag
   *
   * @param tag Tag name (a Choice field)
   *
   * @return The index of the option matching the value (aliases and case ignored), or the index of the default
   *         option when the tag is missing or the value is unknown
   */
  int choice(char const * tag) const;

  /**
   * @brief Sets the value of a tag
   *
   * @param tag Tag name
   * @param value The value, nullptr or empty removes the tag (except "desc")
   */
  void set(char const * tag, char const * value);

  /** @brief The configurations this item belongs to */
  MachineConf * conf() const                 { return m_conf; }

  /**
   * @brief Determines whether the configuration is built in (see MachineConf::setBuiltIn())
   *
   * Built in configurations are not saved, the launcher doesn't edit or remove them: it edits a copy (MachineConf::clone()).
   */
  bool isBuiltIn() const                     { return m_builtIn; }


private:

  friend class MachineConf;

  struct Pair {
    char * tag;
    char * value;
  };

  MachineConfItem(MachineConf * conf);
  ~MachineConfItem();

  int find(char const * tag) const;
  void unpack();

  MachineConf * m_conf;
  Pair *        m_pairs;
  int           m_count;
  char const *  m_packed;   // built in: tags and values in the setBuiltIn() content
  bool          m_builtIn;
};


/**
 * @brief A list of machine configurations, loaded from and saved to a text file
 *
 * Format of the file: one configuration per line, a sequence of space separated "tag value" pairs in any order.
 * A value with spaces is enclosed in double quotes. Tags are case sensitive (max 6 characters), values up to 256
 * characters, a line without "desc" is discarded. Example:
 *
 *     desc "My MS-DOS"  hd0 HDD_10M.IMG  chs0 306,4,17  boot hd0
 *
 * Paths are relative to the base directory; "http://..." and "https://..." values are URLs.
 *
 * Example:
 *
 *     static const fabgl::MachineConfField Fields[] = {
 *       { "desc", "Description", fabgl::MachineConfFieldType::Text },
 *       { "fd0",  "Floppy A",    fabgl::MachineConfFieldType::File },
 *       { "boot", "Boot from",   fabgl::MachineConfFieldType::Choice, "fd0=Floppy A;hd0=Hard Disk C" },
 *     };
 *     fabgl::MachineConf mconf(Fields, 3, "/SD", "machines.txt", DefaultMachines);
 */
class MachineConf {

public:

  /**
   * @brief Creates the configurations (load() reads the file)
   *
   * @param fields Description of the tags (the array must stay valid)
   * @param fieldsCount Number of fields
   * @param baseDirectory Directory of the configurations file and base of relative paths, for example "/SD"
   * @param filename Name of the configurations file in baseDirectory
   * @param defaultContent Written to the file when it doesn't exist, nullptr = none
   */
  MachineConf(MachineConfField const * fields, int fieldsCount, char const * baseDirectory, char const * filename, char const * defaultContent = nullptr);

  ~MachineConf();

  /**
   * @brief Sets configurations that are always present (for example programs included in the firmware)
   *
   * They come before the ones of the file. They are not saved, and the launcher doesn't edit or remove them
   * (MachineConfItem::isBuiltIn()). An application can work without storage: load() succeeds with the built in
   * configurations when the file can't be read.
   *
   * The content is packed so that the items use it in place, without copies in RAM (it can stay in flash): every tag
   * and value is a zero terminated string, an empty tag ends a configuration, another one ends the list. In a C
   * string literal split the strings after each `\0`, so that a digit can't extend the escape:
   *
   *     static char const BuiltIn[] =
   *       "desc\0" "Space game\0" "prog\0" "space\0" "ipf\0" "15\0" "\0"
   *       "desc\0" "Maze\0" "prog\0" "maze\0" "\0";   // the literal's terminating zero ends the list
   *
   * @param content The configurations (not copied: it must stay valid), nullptr = none
   */
  void setBuiltIn(char const * content)      { m_builtInContent = content; }

  /**
   * @brief Loads the configurations file (creating it with the default content if it doesn't exist)
   *
   * The built in configurations (setBuiltIn()) come first.
   *
   * @return False if the file can't be read and there are no built in configurations
   */
  bool load();

  /**
   * @brief Saves the configurations file (the built in configurations are not written)
   *
   * @return False if the file can't be written
   */
  bool save();

  /** @brief Number of configurations */
  int count() const                          { return m_count; }

  /**
   * @brief Gets a configuration
   *
   * @param index Index of the configuration
   *
   * @return The configuration, nullptr if index is out of range
   */
  MachineConfItem * item(int index) const    { return index >= 0 && index < m_count ? m_items[index] : nullptr; }

  /**
   * @brief Creates a new configuration
   *
   * @param index Position, -1 = append
   * @param desc Description
   *
   * @return The new configuration
   */
  MachineConfItem * insert(int index, char const * desc);

  /**
   * @brief Creates a copy of a configuration, with all its tags (description "Copy of ...")
   *
   * The copy of a built in configuration is a normal one: it can be edited, removed and saved. Call save() to write it
   * to the file.
   *
   * @param index Index of the configuration to copy
   *
   * @return Index of the copy: after the original, or at the end of the list if the original is built in. -1 if index is
   *         out of range
   */
  int clone(int index);

  /**
   * @brief Removes a configuration
   *
   * @param index Index of the configuration
   */
  void remove(int index);

  /**
   * @brief Gets the description of a tag
   *
   * @param tag Tag name
   *
   * @return The field, nullptr if the tag is not described
   */
  MachineConfField const * field(char const * tag) const;

  /** @brief The fields */
  MachineConfField const * fields() const    { return m_fields; }

  /** @brief Number of fields */
  int fieldsCount() const                    { return m_fieldsCount; }

  /** @brief Base directory ("/SD") */
  char const * baseDirectory() const         { return m_baseDir; }

  /**
   * @brief Builds the full path of a file relative to the base directory
   *
   * @param path Relative path (for example "disks/dos.img")
   * @param dest Destination buffer
   * @param destSize Size of dest
   */
  void fullPath(char const * path, char * dest, size_t destSize) const;

  /**
   * @brief Size of a file relative to the base directory (directory entry only: no seek to the end)
   *
   * @param path Relative path
   *
   * @return The size in bytes, -1 if the file doesn't exist
   */
  int64_t fileSize(char const * path) const;

  /**
   * @brief Determines where a disk image is
   *
   * A URL is downloaded to the base directory with the name of its last part (see MachineImageInfo).
   *
   * @param value The value of a File tag (path or URL), may be nullptr
   *
   * @return State, size and name of the image
   */
  MachineImageInfo imageInfo(char const * value) const;

  /**
   * @brief Determines whether a value is a URL (http:// or https://)
   *
   * @param value The value
   *
   * @return True for a URL
   */
  static bool isURL(char const * value);

  // helpers for the Choice options ("value|alias=Label;...")
  static int optionsCount(char const * options);
  static int matchOption(char const * options, char const * value);
  static void optionValue(char const * options, int index, char * dest, size_t destSize);
  static void optionLabel(char const * options, int index, char * dest, size_t destSize);

  // index of the default option of a Choice field
  int defaultOption(MachineConfField const * field) const;


private:

  void clear();
  char const * canonicalTag(char const * tag) const;
  bool addLoaded(MachineConfItem * item);
  void parse(FILE * file);

  MachineConfField const * m_fields;
  int                      m_fieldsCount;
  char *                   m_baseDir;
  char *                   m_filename;
  char const *             m_defaultContent;
  char const *             m_builtInContent;
  MachineConfItem * *      m_items;
  int                      m_count;
};



/** \ingroup Enumerations
 * @brief Colors of the texts of the launcher (mapped to the theme colors)
 */
enum class LauncherColor : uint8_t {
  Text,       /**< Normal text */
  Dim,        /**< Secondary text */
  Accent,     /**< Values */
  Good,       /**< Green: ready */
  Warning,    /**< Amber */
  Error,      /**< Red */
};


/** \ingroup Enumerations
 * @brief Icon of a configuration in the launcher list
 */
enum class LauncherIcon : uint8_t {
  None,       /**< No icon */
  Computer,   /**< Compact computer */
  Floppy,     /**< Floppy disk */
  HardDisk,   /**< Hard disk */
};


/**
 * @brief What the launcher shows of a configuration, filled by MachineLauncher::onLoadItem
 *
 * The launcher fills it once when it opens (painting doesn't access the storage). Strings are copied.
 */
class MachineLauncherItem {

public:

  /** @brief The configuration */
  MachineConfItem * conf;

  /** @brief Icon in the list */
  LauncherIcon      icon;

  /**
   * @brief Sets the state shown in the list below the description
   *
   * When not set, the state comes from the images added with addImage(): the worst one.
   *
   * @param color Color of the text and of the dot
   * @param text Text (for example "Ready")
   */
  void setState(LauncherColor color, char const * text);

  /**
   * @brief The configuration can't start: Run shows this message instead of starting it
   *
   * @param message Explanation, for example "ROM not found: copy it to the SD card"
   */
  void setCannotRun(char const * message);

  /**
   * @brief Adds a "label  value" row to the details
   *
   * @param label Label
   * @param value Value
   * @param color Color of the value
   */
  void addField(char const * label, char const * value, LauncherColor color = LauncherColor::Accent);

  /**
   * @brief Adds a drive to the details (below the fields)
   *
   * @param badge Short drive name in a badge ("A:", "INT")
   * @param primary The badge is highlighted (boot drive)
   * @param name Image name, nullptr = "(empty)"
   * @param status Text below the name, nullptr = none
   * @param statusColor Color of status
   * @param extra Dim text below the status (for example the geometry), nullptr = none
   */
  void addDrive(char const * badge, bool primary, char const * name, char const * status, LauncherColor statusColor, char const * extra = nullptr);

  /**
   * @brief Adds a drive with a disk image given as path or URL (see MachineConf::imageInfo())
   *
   * The status text says where the image is ("On SD card, 1.4 MB", "Downloaded at start"...). The worst image
   * gives the state of the item, unless setState() is called.
   *
   * @param badge Short drive name in a badge ("A:")
   * @param primary The badge is highlighted (boot drive)
   * @param value Path or URL, nullptr or empty = drive not used (nothing is added)
   * @param extra Dim text below the status, nullptr = none
   *
   * @return Where the image is
   */
  MachineImageState addImage(char const * badge, bool primary, char const * value, char const * extra = nullptr);

  /**
   * @brief Sets a text shown below the fields and the drives of the details (for example how to use a program)
   *
   * The text is wrapped at the spaces, a new line character starts a new paragraph. What doesn't fit in the details is cut.
   *
   * @param text The text, nullptr = none
   */
  void setNotes(char const * text);


private:

  friend class MachineLauncherApp;
  friend class MachineLauncher;

  static constexpr int MaxFields = 8;
  static constexpr int MaxDrives = 4;

  struct Field {
    char *        label;
    char *        value;
    LauncherColor color;
  };

  struct Drive {
    char *        badge;
    char *        name;
    char *        status;
    char *        extra;
    LauncherColor statusColor;
    bool          primary;
  };

  MachineLauncherItem();
  ~MachineLauncherItem();

  void reset();
  void freeDetails();

  char *            m_stateText;
  LauncherColor     m_stateColor;
  char *            m_cannotRun;
  char *            m_notes;
  MachineImageState m_worstImage;
  Field *           m_fields;   // MaxFields, allocated by addField(): only the selected item keeps the details
  int               m_fieldsCount;
  Drive *           m_drives;   // MaxDrives, allocated by addDrive()
  int               m_drivesCount;
};


/**
 * @brief Interface of the configuration editor, given to MachineLauncher::onEditorChange
 */
class MachineConfEditor {
public:
  virtual ~MachineConfEditor() { }

  /** @brief The configuration being edited (the values of the controls are written to it by Save) */
  virtual MachineConfItem * item() = 0;

  /**
   * @brief Value of a field in the editor (Choice: the value of the selected option)
   *
   * @param tag Tag name
   *
   * @return The value, empty string if none
   */
  virtual char const * value(char const * tag) = 0;

  /**
   * @brief Replaces the options of a Choice field
   *
   * @param tag Tag name (a Choice field)
   * @param options The new options (copied), same format of MachineConfField::options
   * @param selectValue Value to select, if not found the first option is selected
   */
  virtual void setChoices(char const * tag, char const * options, char const * selectValue) = 0;
};


/**
 * @brief Format of a disk image created by the "Create Disk Image" button of the configuration editor
 */
struct DiskImageFormat {
  char const * name;      /**< Name in the menu ("Floppy 1.44M (FAT12)") */
  int          sizeKB;    /**< Size in KB, 0 = ask the size in MB (hard disk) */
  bool         FAT12;     /**< MS-DOS formatted floppy (sizeKB = 320, 360, 720, 1200, 1440 or 2880), otherwise zero filled */
  bool      (* create)(char const * filename, int64_t size, InputBox * inputBox) = nullptr;  /**< Creates the image instead of the library (for example formatted for the emulated computer): full path, size in bytes. Returns false if it can't */
};


/**
 * @brief Start screen of an emulator: chooses a machine configuration
 *
 * The launcher shows the configurations on the left (icon, description, state), the details of the selected one on
 * the right, the commands below (Run, Edit, New, Clone, Remove, Files and the ones added with addCommand()). With
 * setAutoRun() the selected configuration starts by itself, unless a key is pressed or the mouse is moved. Edit, New and
 * Clone (a copy of the selected configuration, also of a built in one) open the configuration editor, built from the fields
 * of MachineConf. run() returns when a configuration is started.
 *
 * The InputBox must be started (InputBox::begin()) with a palette prepared by the theme
 * (uiDarkTheme::setupPalette()). The dialogs opened through the InputBox (Remove, Files, the commands) use the
 * theme and the header set by uiDarkTheme::apply(InputBox *, ...), if called.
 *
 * Example:
 *
 *     fabgl::MachineLauncher launcher(&ibox, &theme, &mconf, "My Emulator", "www.fabgl.com");
 *     launcher.onLoadItem = [&](fabgl::MachineLauncherItem * item) {
 *       item->addField("CPU", item->conf->choice("cpu") ? "80286" : "8086");
 *       item->addImage("A:", true, item->conf->get("fd0"));
 *     };
 *     auto conf = launcher.run(preferences.getInt("dconf", 0));
 *     preferences.putInt("dconf", launcher.selectedIndex());
 */
class MachineLauncher {

public:

  /**
   * @brief Creates the launcher
   *
   * @param inputBox The InputBox used for the dialogs (already started)
   * @param theme The theme (palette already set up)
   * @param conf The machine configurations (run() loads them)
   * @param title Title in the header of the screens
   * @param subtitle Small text at the right of the title, nullptr = none
   */
  MachineLauncher(InputBox * inputBox, uiDarkTheme * theme, MachineConf * conf, char const * title, char const * subtitle = nullptr);

  ~MachineLauncher();

  /**
   * @brief Shows the launcher until a configuration is started
   *
   * @param selectedIndex Configuration selected at start (for example saved by the previous run)
   *
   * @return The configuration to start (valid until the MachineConf is reloaded or destroyed)
   */
  MachineConfItem * run(int selectedIndex = 0);

  /** @brief Index of the configuration returned by run() */
  int selectedIndex()                        { return m_selected; }

  /**
   * @brief Seconds before the selected configuration starts by itself (only the first time the launcher is shown)
   *
   * @param seconds Seconds, 0 = never (default)
   */
  void setAutoRun(int seconds)               { m_autoRun = seconds; }

  /**
   * @brief Adds a command (button and key) executed by the launcher loop
   *
   * The launcher closes, the action runs (it can use the InputBox), then the launcher opens again.
   *
   * @param label Button text
   * @param key Key (for example VK_F4)
   * @param keyName Name of the key in the hints ("F4")
   * @param action Function to run
   */
  template <typename Func>
  void addCommand(char const * label, VirtualKey key, char const * keyName, Func action) {
    if (m_commandsCount < MaxCommands) {
      auto & cmd   = m_commands[m_commandsCount++];
      cmd.label    = label;
      cmd.key      = key;
      cmd.keyName  = keyName;
      cmd.action   = action;
    }
  }

  /**
   * @brief Text at the right of the status line (for example "WiFi: MyNetwork"), copied
   *
   * @param text The text, nullptr = none
   */
  void setStatusText(char const * text);

  /**
   * @brief Replaces the hints of the status line (default: the keys of the commands)
   *
   * @param text The hints, nullptr = default. Not copied
   */
  void setHints(char const * text)           { m_hints = text; }

  /**
   * @brief Formats offered by the "Create Disk Image" button of the editor (no button when not set)
   *
   * @param formats The formats (the array must stay valid)
   * @param count Number of formats
   * @param defaultFilename Proposed file name, for example "newimage.img"
   */
  void setDiskImageFormats(DiskImageFormat const * formats, int count, char const * defaultFilename);

  /** @brief Width of the list of configurations (default 270) */
  void setListWidth(int value)               { m_listWidth = value; }

  /**
   * @brief Title above the list of configurations
   *
   * @param text The title (not copied), default "Machines"
   */
  void setListTitle(char const * text)       { m_listTitle = text; }

  /**
   * @brief Groups the configurations of the list by the value of a tag
   *
   * The list shows a header before the configurations of each group. When the tag is a Choice field the groups are
   * in the order of its options and the headers are the option labels (a missing tag is the default option),
   * otherwise they are the values in the order they first appear. The copy of a built in configuration (Clone) doesn't
   * have the tag: it goes in the default group.
   *
   * @param tag Tag name (not copied), nullptr = no groups (default)
   */
  void setGroupTag(char const * tag)         { m_groupTag = tag; }

  /**
   * @brief Fills what the launcher shows of a configuration (state, details, drives)
   *
   * Called for every configuration when the launcher opens, then again for the configuration that gets selected: only
   * the selected one keeps its details (fields, drives, notes), so that long lists fit in RAM. Without it the launcher
   * shows only the descriptions.
   */
  Delegate<MachineLauncherItem *> onLoadItem;

  /**
   * @brief Called by the configuration editor when it opens (tag = nullptr) and when a Choice changes (its tag)
   *
   * Use MachineConfEditor::setChoices() to make a field depend on another (for example the RAM sizes of a model).
   */
  Delegate<MachineConfEditor *, char const *> onEditorChange;

  /**
   * @brief Creates an MS-DOS formatted (FAT12) floppy image
   *
   * @param filename Full path of the file
   * @param sizeKB 320, 360, 720, 1200, 1440 or 2880
   * @param inputBox Shows the progress, nullptr = none
   *
   * @return False if the file can't be created or the size is not supported
   */
  static bool createFAT12FloppyImage(char const * filename, int sizeKB, InputBox * inputBox = nullptr);

  /**
   * @brief Creates a zero filled image
   *
   * @param filename Full path of the file
   * @param size Size in bytes
   * @param inputBox Shows the progress, nullptr = none
   *
   * @return False if the file can't be created
   */
  static bool createBlankImage(char const * filename, int64_t size, InputBox * inputBox = nullptr);


private:

  friend class MachineLauncherApp;
  friend class MachineConfDialog;

  struct Command {
    char const * label;
    VirtualKey   key;
    char const * keyName;
    Delegate<>   action;
  };

  static constexpr int MaxCommands = 4;

  bool edit(MachineConfItem * item);
  void paintHeader(Canvas * canvas);
  void createDiskImage(InputBox * ibox);

  InputBox *              m_ibox;
  uiDarkTheme *           m_theme;
  MachineConf *           m_conf;
  char const *            m_title;
  char const *            m_subtitle;
  int                     m_selected;
  int                     m_autoRun;
  int                     m_listWidth;
  char const *            m_listTitle;
  char const *            m_groupTag;
  char const *            m_hints;
  char *                  m_statusText;
  Command                 m_commands[MaxCommands];
  int                     m_commandsCount;
  DiskImageFormat const * m_imageFormats;
  int                     m_imageFormatsCount;
  char const *            m_imageFilename;
};



} // end of namespace
