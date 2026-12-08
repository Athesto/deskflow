/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2011 Nick Bolton
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "OSXKeyStateTests.h"

#include "base/EventQueue.h"

#include <Carbon/Carbon.h>
#include <IOKit/hidsystem/IOLLEvent.h>

#define SHIFT_ID_L kKeyShift_L
#define SHIFT_ID_R kKeyShift_R
#define SHIFT_BUTTON 57
#define A_CHAR_ID 0x00000061
#define A_CHAR_BUTTON 001

void OSXKeyStateTests::initTestCase()
{
  m_arch.init();
  m_log.setFilter(LogLevel::Level::Verbose);
}

void OSXKeyStateTests::mapModifiersFromOSX_OSXMask()
{
  deskflow::KeyMap keyMap;
  EventQueue eventQueue;
  OSXKeyState keyState(&eventQueue, keyMap, {"en"}, true);

  KeyModifierMask outMask = 0;

  uint32_t shiftMask = 0 | kCGEventFlagMaskShift;
  outMask = keyState.mapModifiersFromOSX(shiftMask);
  QCOMPARE(outMask, KeyModifierShift);

  uint32_t ctrlMask = 0 | kCGEventFlagMaskControl;
  outMask = keyState.mapModifiersFromOSX(ctrlMask);
  QCOMPARE(outMask, KeyModifierControl);

  uint32_t altMask = 0 | kCGEventFlagMaskAlternate;
  outMask = keyState.mapModifiersFromOSX(altMask);
  QCOMPARE(outMask, KeyModifierAlt);

  uint32_t cmdMask = 0 | kCGEventFlagMaskCommand;
  outMask = keyState.mapModifiersFromOSX(cmdMask);
  QCOMPARE(outMask, KeyModifierSuper);

  uint32_t capsMask = 0 | kCGEventFlagMaskAlphaShift;
  outMask = keyState.mapModifiersFromOSX(capsMask);
  QCOMPARE(outMask, KeyModifierCapsLock);

  uint32_t numMask = 0 | kCGEventFlagMaskNumericPad;
  outMask = keyState.mapModifiersFromOSX(numMask);
  QCOMPARE(outMask, KeyModifierNumLock);
}

void OSXKeyStateTests::optionKeysPreserveSide()
{
  deskflow::KeyMap keyMap;
  EventQueue events;
  OSXKeyState keyState(&events, keyMap, {"en"}, true);

  struct OptionEvent
  {
    EventTypes type;
    KeyID key;
    KeyButton button;
    KeyModifierMask mask;
  };

  std::vector<OptionEvent> actual;
  const auto record = [&actual](const Event &event) {
    const auto *info = static_cast<const IKeyState::KeyInfo *>(event.getData());
    actual.push_back({event.getType(), info->m_key, info->m_button, info->m_mask});
  };
  using enum EventTypes;
  events.addHandler(KeyStateKeyDown, this, record);
  events.addHandler(KeyStateKeyUp, this, record);

  const auto flagsChanged = [&](uint32_t key, CGEventFlags flags) {
    keyState.handleModifierKeys(this, keyState.getActiveModifiers(), keyState.mapModifiersFromOSX(flags), key, flags);
  };

  constexpr auto left = kCGEventFlagMaskAlternate | NX_DEVICELALTKEYMASK;
  constexpr auto right = kCGEventFlagMaskAlternate | NX_DEVICERALTKEYMASK;
  flagsChanged(kVK_RightOption, right);
  flagsChanged(kVK_RightOption, 0);
  flagsChanged(kVK_RightOption, right);
  flagsChanged(kVK_Option, left | right);
  flagsChanged(kVK_RightOption, left);
  flagsChanged(kVK_Option, 0);
  flagsChanged(kVK_Option, left);
  flagsChanged(kVK_RightOption, left | right);
  flagsChanged(kVK_Option, right);
  flagsChanged(kVK_RightOption, 0);

  events.addEvent(Event(Quit));
  events.loop();

  const std::vector<OptionEvent> expected{
      {KeyStateKeyDown, kKeyAlt_R, 0x003e, KeyModifierAlt},
      {KeyStateKeyUp, kKeyAlt_R, 0x003e, 0},
      {KeyStateKeyDown, kKeyAlt_R, 0x003e, KeyModifierAlt},
      {KeyStateKeyDown, kKeyAlt_L, 0x003b, KeyModifierAlt},
      {KeyStateKeyUp, kKeyAlt_R, 0x003e, KeyModifierAlt},
      {KeyStateKeyUp, kKeyAlt_L, 0x003b, 0},
      {KeyStateKeyDown, kKeyAlt_L, 0x003b, KeyModifierAlt},
      {KeyStateKeyDown, kKeyAlt_R, 0x003e, KeyModifierAlt},
      {KeyStateKeyUp, kKeyAlt_L, 0x003b, KeyModifierAlt},
      {KeyStateKeyUp, kKeyAlt_R, 0x003e, 0},
  };
  QVERIFY(!actual.empty());
  QCOMPARE(actual.front().key, kKeyAlt_R);
  QCOMPARE(actual.size(), expected.size());
  for (size_t i = 0; i < expected.size(); ++i) {
    QCOMPARE(actual[i].type, expected[i].type);
    QCOMPARE(actual[i].key, expected[i].key);
    QCOMPARE(actual[i].button, expected[i].button);
    QCOMPARE(actual[i].mask, expected[i].mask);
  }
  QCOMPARE(keyState.getActiveModifiers(), KeyModifierMask{0});
  QVERIFY(!keyState.isKeyDown(0x003b));
  QVERIFY(!keyState.isKeyDown(0x003e));
}

void OSXKeyStateTests::incomingAltGrAndAccentedCharMappedInActiveGroup()
{
  class RecordingOSXKeyState : public OSXKeyState
  {
  public:
    RecordingOSXKeyState(IEventQueue *events, deskflow::KeyMap &keyMap, std::vector<std::string> layouts, bool langSync)
        : OSXKeyState(events, keyMap, std::move(layouts), langSync)
    {
    }

    int32_t pollActiveGroup() const override
    {
      return m_activeGroup;
    }

    KeyModifierMask pollActiveModifiers() const override
    {
      return 0;
    }

    void pollPressedKeys(KeyButtonSet &) const override
    {
    }

  protected:
    void getKeyMap(deskflow::KeyMap &) override
    {
    }

    void fakeKey(const Keystroke &keystroke) override
    {
      m_faked.push_back(keystroke);
    }

  public:
    int32_t m_activeGroup = 1;
    std::vector<Keystroke> m_faked;
  };

  constexpr KeyID kAacute = 0x00e1;
  constexpr KeyButton kRightOptionButton = 0x003e;
  constexpr KeyButton kAButton = 0x0001;
  constexpr KeyButton kLinuxAltGrServerButton = 0x006c;
  constexpr KeyButton kLinuxAServerButton = 0x0026;

  deskflow::KeyMap keyMap;
  deskflow::KeyMap::KeyItem rightOpt;
  rightOpt.m_id = kKeyAlt_R;
  rightOpt.m_button = kRightOptionButton;
  rightOpt.m_group = 1;
  deskflow::KeyMap::initModifierKey(rightOpt);
  keyMap.addKeyEntry(rightOpt);

  deskflow::KeyMap::KeyItem aAcute;
  aAcute.m_id = kAacute;
  aAcute.m_button = kAButton;
  aAcute.m_group = 1;
  aAcute.m_required = KeyModifierAlt;
  aAcute.m_sensitive = KeyModifierAlt | KeyModifierShift;
  keyMap.addKeyEntry(aAcute);
  keyMap.finish();

  EventQueue events;
  RecordingOSXKeyState keyState(&events, keyMap, {"en", "en"}, false);

  keyState.fakeKeyDown(kKeyAltGr, KeyModifierNumLock, kLinuxAltGrServerButton, "en");
  QVERIFY(!keyState.m_faked.empty());
  QCOMPARE(keyState.m_faked.back().m_type, deskflow::KeyMap::Keystroke::KeyType::Button);
  QCOMPARE(keyState.m_faked.back().m_data.m_button.m_button, kRightOptionButton);

  keyState.m_faked.clear();
  keyState.fakeKeyDown(kAacute, KeyModifierNumLock | KeyModifierAltGr, kLinuxAServerButton, "en");
  QVERIFY(!keyState.m_faked.empty());
  QCOMPARE(keyState.m_faked.back().m_type, deskflow::KeyMap::Keystroke::KeyType::Button);
  QCOMPARE(keyState.m_faked.back().m_data.m_button.m_button, kAButton);

  keyState.m_faked.clear();
  QVERIFY(keyState.fakeKeyRepeat(kAacute, KeyModifierNumLock | KeyModifierAltGr, 1, kLinuxAServerButton, "en"));
  QVERIFY(!keyState.m_faked.empty());
  QCOMPARE(keyState.m_faked.back().m_data.m_button.m_button, kAButton);
}

void OSXKeyStateTests::fakePollShift()
{
  deskflow::KeyMap keyMap;
  EventQueue eventQueue;
  OSXKeyState keyState(&eventQueue, keyMap, {"en"}, true);
  keyState.updateKeyMap();

  keyState.fakeKeyDown(SHIFT_ID_L, 0, 1, "en");
  QVERIFY(isKeyPressed(keyState, SHIFT_BUTTON));

  keyState.fakeKeyUp(1);
  QVERIFY(!isKeyPressed(keyState, SHIFT_BUTTON));

  keyState.fakeKeyDown(SHIFT_ID_R, 0, 2, "en");
  QVERIFY(isKeyPressed(keyState, SHIFT_BUTTON));

  keyState.fakeKeyUp(2);
  QVERIFY(!isKeyPressed(keyState, SHIFT_BUTTON));
}

void OSXKeyStateTests::fakePollChar()
{
  deskflow::KeyMap keyMap;
  EventQueue eventQueue;
  OSXKeyState keyState(&eventQueue, keyMap, {"en"}, true);
  keyState.updateKeyMap();

  keyState.fakeKeyDown(A_CHAR_ID, 0, 1, "en");
  QVERIFY(isKeyPressed(keyState, A_CHAR_BUTTON));

  keyState.fakeKeyUp(1);
  QVERIFY(!isKeyPressed(keyState, A_CHAR_BUTTON));

  // HACK: delete the key in case it was typed into a text editor.
  // we should really set focus to an invisible window.
  keyState.fakeKeyDown(kKeyBackSpace, 0, 2, "en");
  keyState.fakeKeyUp(2);
}

void OSXKeyStateTests::fakePollCharWithModifier()
{
  deskflow::KeyMap keyMap;
  EventQueue eventQueue;
  OSXKeyState keyState(&eventQueue, keyMap, {"en"}, true);
  keyState.updateKeyMap();

  keyState.fakeKeyDown(A_CHAR_ID, KeyModifierShift, 1, "en");
  QVERIFY(isKeyPressed(keyState, A_CHAR_BUTTON));

  keyState.fakeKeyUp(1);
  QVERIFY(!isKeyPressed(keyState, A_CHAR_BUTTON));

  // HACK: delete the key in case it was typed into a text editor.
  // we should really set focus to an invisible window.
  keyState.fakeKeyDown(kKeyBackSpace, 0, 2, "en");
  keyState.fakeKeyUp(2);
}

bool OSXKeyStateTests::isKeyPressed(const OSXKeyState &keyState, KeyButton button)
{
  // HACK: allow os to realize key state changes.
  Arch::sleep(.2);

  IKeyState::KeyButtonSet pressed;
  keyState.pollPressedKeys(pressed);

  IKeyState::KeyButtonSet::const_iterator it;
  for (it = pressed.begin(); it != pressed.end(); ++it) {
    LOG_DEBUG("checking key %d", *it);
    if (*it == button) {
      return true;
    }
  }
  return false;
}

QTEST_MAIN(OSXKeyStateTests)
