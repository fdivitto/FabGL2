/*
  Created by Fabrizio Di Vittorio (fdivitto2013@gmail.com) - <http://www.fabgl.com>
  Copyright (c) 2019-2027 Fabrizio Di Vittorio.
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
 * @brief FabTouch: pages, tabs, navigation, settings, and what opens over the page
 */


#include <vector>

#include "ftbasic.h"


namespace fabgl {
namespace touch {


/** @addtogroup touch
 *  @{ */


/**
 * @brief Pages side by side: the finger moves from one to the next
 *
 * The children can be of any kind. Pages made with addPage() scroll vertically and fill the pager. In a Column it takes the
 * free height; otherwise set its height with setSize().
 */
class Pager : public Widget {

public:

  Pager()                        { m_grow = 1; }

  Page & addPage()               { return add<Page>(); }

  /** @brief See Widget::setSize(). With a height it no longer takes the free space */
  void setSize(int width, int height)               { Widget::setSize(width, height); setGrow(height ? 0 : 1); }

  int  count() const;
  int  index() const             { return m_index; }

  /** @brief Shows a page without calling onChange() */
  void setIndex(int value, bool animated = true);

  /** @brief Called when the user changes the page */
  void onChange(std::function<void(int)> callback)  { m_onChange = std::move(callback); }

  /** @brief The page and the value follow each other */
  void bind(Value<int> & value);

  /** @brief Dots below the pages, one for each page */
  void setDots(bool value)       { m_dots = value; requestLayout(); invalidate(); }

protected:

  friend class App;

  Size measure(int width) override;
  void layout() override;
  void drawOver(Painter & painter) override;
  bool animate(float seconds) override;
  Pager * asPager() override     { return this; }

  // finger
  bool moving() const            { return m_state == State::Free; }
  bool finish();                                                // ends a movement that has almost arrived
  bool canMove(int dx) const     { return dx > 0 ? m_index > 0 : m_index < count() - 1; }
  void hold();
  void dragBy(int dx);
  void drop(float speed);

private:

  enum class State : uint8_t { Idle, Held, Free };

  void arrange();                // positions of the pages
  void changeByUser(int value);

  int    m_index = 0;
  int    m_start = 0;            // page under the finger at the start
  float  m_drag  = 0;            // pages, on a VGA
  Spring m_shown;
  State  m_state = State::Idle;
  bool   m_dots  = false;
  std::function<void(int)> m_onChange;
  Value<int> *             m_source = nullptr;
};


/** @brief Names of the tabs, with a line below the current one */
class TabBar : public Choice {
protected:
  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  focusRadius() const override  { return dp(6); }
};


/** @brief Bar at the bottom of the screen with icons and names */
class NavBar : public Choice {
public:
  /** @brief Number over an icon, 0 = none */
  void setBadge(int item, int value);
protected:
  Size measure(int width) override;
  void draw(Painter & painter) override;
  int  focusRadius() const override  { return dp(6); }
};


/**
 * @brief Pages with their names above
 *
 * Example:
 *
 *     auto & tabs = page.add<Tabs>();
 *     tabs.addTab("Sound").add<Slider>();
 *     tabs.addTab("Display").add<Switch>();
 */
class Tabs : public Column {

public:

  Tabs();

  /** @brief See Widget::setSize(). With a height it no longer takes the free space */
  void setSize(int width, int height)               { Widget::setSize(width, height); setGrow(height ? 0 : 1); }

  Page & addTab(char const * text, Icon icon = Icon::None);

  Pager & pager()                { return m_pager; }
  void setIndex(int value)       { m_value = value; }
  int  index() const             { return m_value; }
  void onChange(std::function<void(int)> callback)  { m_value.onChange(std::move(callback)); }

private:

  Value<int> m_value = 0;
  TabBar &   m_bar;
  Pager &    m_pager;
};


/**
 * @brief The sections of an application: full screen pages and a NavBar
 *
 * It is made to be the only child of App::page(), which must not have a border:
 *
 *     app.page().setPadding(0);
 *     auto & view = app.page().add<NavView>();
 *     auto & home = view.addPage("Home", Icon::Home);
 */
class NavView : public Column {

public:

  NavView();

  Page & addPage(char const * text, Icon icon);

  Pager &  pager()               { return m_pager; }
  NavBar & bar()                 { return m_bar; }
  void setIndex(int value)       { m_value = value; }
  int  index() const             { return m_value; }
  void onChange(std::function<void(int)> callback)  { m_value.onChange(std::move(callback)); }

private:

  Value<int> m_value = 0;
  Pager &    m_pager;
  NavBar &   m_bar;
};


/** @brief A card that opens and closes when its title is pressed. add() adds to the part that opens */
class Expander : public Card {

public:

  Expander(char const * title, bool open = false);

  void setOpen(bool value, bool animated = true);
  bool isOpen() const            { return m_open; }

  /** @brief Called when the user opens or closes it */
  void onChange(std::function<void(bool)> callback)  { m_onChange = std::move(callback); }

protected:

  Widget & content() override    { return m_body ? *(Widget *) m_body : *this; }
  bool animate(float seconds) override;

private:

  friend class Accordion;

  // the part that opens: its height is a part of the natural one
  class Body : public Column {
  public:
    float m_share = 0;
  protected:
    Size measure(int width) override;
    bool clipsChildren() const override  { return true; }
  };

  class Title : public Button {
  public:
    using Button::Button;
  protected:
    Size measure(int width) override;
    void draw(Painter & painter) override;
  };

  Title * m_title = nullptr;
  Body *  m_body  = nullptr;
  bool    m_open  = false;
  std::function<void(bool)> m_onChange;
  std::function<void()>     m_opened;
};


/** @brief Column of Expander: only one is open */
class Accordion : public Column {
public:
  Expander & addSection(char const * title);
};


/** @brief A row of a SettingsList: icon, name, detail, and a control on the right added with add() */
class SettingsRow : public Row {

public:

  SettingsRow(Icon icon, char const * text, char const * detail);

  void setDetail(char const * value);

protected:

  void draw(Painter & painter) override;
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;
  int  focusRadius() const override  { return dp(6); }

private:

  void setDown(bool value);

  Label * m_detail = nullptr;
  bool    m_down   = false;
};


/**
 * @brief A list of settings on a card
 *
 * Example:
 *
 *     auto & list = page.add<SettingsList>();
 *     list.addSwitch(Icon::Wifi, "WiFi", "Connected").bind(wifi);
 *     list.addRow(Icon::Sun, "Brightness").add<Slider>().bind(brightness);
 *     list.addLink(Icon::Gear, "Advanced", "", [] { ... });
 */
class SettingsList : public Card {

public:

  SettingsList()                 { m_padding = 0; m_gap = 0; }

  SettingsRow & addRow(Icon icon, char const * text, char const * detail = "");

  /** @brief The switch changes also with a tap on the row */
  Switch & addSwitch(Icon icon, char const * text, char const * detail = "", bool on = false);

  /** @brief A row that opens something */
  SettingsRow & addLink(Icon icon, char const * text, char const * detail, std::function<void()> onClick);
};



/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// over the page


class Layer;


/** @brief The card of a Layer. It scrolls when its content is taller than the screen */
class Panel : public Scroll {

public:

  Panel(Layer & layer) : m_layer(layer) { }

protected:

  friend class Layer;

  void draw(Painter & painter) override;
  int  overflow() const override { return Card::shadowSize(); }
  int  touchDistance(int x, int y) const override;
  Drag dragKind() const override;
  void pressed(int x, int y) override;
  void moved(int x, int y) override;
  void released(int x, int y) override;
  void canceled() override;

private:

  Layer & m_layer;
  int     m_startX = 0, m_startY = 0;
  bool    m_grip   = false;
};


/** @brief Base of what opens over the page. See App::show() */
class Layer : public Widget {

public:

  ~Layer();

  /** @brief Closes and deletes it */
  void close();

  /** @brief Called when it starts to close */
  void onClose(std::function<void()> callback)      { m_onClose = std::move(callback); }

  /** @brief True (default): it is closed by a tap outside, by ESC and, when it comes from a side, by the finger */
  void setDismissable(bool value)                   { m_dismissable = value; }

protected:

  friend class App;
  friend class Panel;

  Layer(bool modal, bool scrim);

  enum class Side : uint8_t { None, Bottom, Left };

  // position of the panel when it is open
  virtual Area panelArea() = 0;

  // control that receives the focus of the keyboard, nullptr = the first one
  virtual Widget * firstFocus()                     { return nullptr; }

  Widget & content() override;
  Size measure(int) override                        { return Size { 0, 0 }; }
  void layout() override;
  void draw(Painter & painter) override;
  int  touchDistance(int x, int y) const override;
  void released(int x, int y) override;
  bool animate(float seconds) override;

  Size panelSize(int width);     // natural size of the panel
  void invalidateAll();
  Area solidArea() const;        // part of the screen completely covered

  Panel * m_panel   = nullptr;
  Side    m_side    = Side::None;
  bool    m_modal;
  bool    m_scrim;
  bool    m_passive = false;     // never receives the input
  bool    m_dismissable = true;
  bool    m_closing = false;
  int     m_inset   = 0;         // pixels covered by the keyboard, at the bottom
  float   m_open    = 0;         // 0..1
  int     m_drag    = 0;         // pixels, toward its side
  int     m_timer   = 0;
  std::function<void()> m_onClose;
  std::function<void()> m_gone;  // it is being deleted
};


/** @brief Window in the middle of the screen: title, text, other controls added with add(), buttons */
class Dialog : public Layer {

public:

  Dialog(char const * title, char const * text = "");

  /** @brief Adds a button, which closes the dialog after calling the function */
  Button & addButton(char const * text, std::function<void()> onClick = nullptr, ButtonStyle style = ButtonStyle::Filled);

protected:

  Area panelArea() override;
  Widget & content() override    { return m_body ? *(Widget *) m_body : Layer::content(); }

private:

  Column * m_body    = nullptr;
  Row *    m_buttons = nullptr;
};


/** @brief Panel that comes from the bottom. It can be closed by dragging it down */
class BottomSheet : public Layer {
public:
  BottomSheet(char const * title = "");
protected:
  Area panelArea() override;
};


/** @brief An item of a Menu or of a Drawer */
class MenuItem : public Button {
public:
  MenuItem(char const * text, Icon icon = Icon::None, bool checked = false);
protected:
  Size measure(int width) override;
  void draw(Painter & painter) override;
};


/** @brief Panel that comes from the left, for the sections of an application */
class Drawer : public Layer {

public:

  Drawer(char const * title = "");

  /** @brief The drawer closes, then the function is called */
  MenuItem & addItem(char const * text, Icon icon, std::function<void()> onClick, bool current = false);

protected:

  Area panelArea() override;
};


/** @brief List of commands next to a control */
class Menu : public Layer {

public:

  Menu(Widget const & anchor);

  MenuItem & addItem(char const * text, std::function<void()> onClick, Icon icon = Icon::None, bool checked = false);

protected:

  Area panelArea() override;
  Widget * firstFocus() override { return m_checked; }

private:

  Area     m_anchor;
  Widget * m_checked = nullptr;
};


/** @brief A button that opens a list of options and shows the chosen one */
class Dropdown : public Button {

public:

  Dropdown(std::vector<std::string> options, int index = 0);
  ~Dropdown();

  int  index() const             { return m_index; }

  /** @brief Changes the choice without calling onSelect() */
  void setIndex(int value);

  /** @brief Called when the user chooses an option */
  void onSelect(std::function<void(int)> callback)  { m_onSelect = std::move(callback); }

  /** @brief The choice and the value follow each other */
  void bind(Value<int> & value);

protected:

  Size measure(int width) override;
  void draw(Painter & painter) override;
  void clicked() override;

private:

  std::vector<std::string>  m_options;
  int                       m_index;
  Layer *                   m_menu = nullptr;
  std::function<void(int)>  m_onSelect;
  Value<int> *              m_source = nullptr;
};


/** @brief Message at the bottom of the screen. See App::toast() */
class Toast : public Layer {
public:
  Toast(char const * text, char const * action, std::function<void()> onAction);
protected:
  Area panelArea() override;
};


/** @brief Small text next to a control. See Widget::setTooltip() */
class Tooltip : public Layer {
public:
  Tooltip(char const * text, Area const & anchor);
protected:
  Area panelArea() override;
private:
  Area m_anchor;
};


/** @} */


} } // end of namespaces
