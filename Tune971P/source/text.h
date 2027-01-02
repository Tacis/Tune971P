// text.h - everything the app says, in English and Ukrainian.
#pragma once

enum Language { English, Ukrainian };
extern Language g_language;
void ChooseLanguage();                      // the one that the user has switched to, otherwise by the language of Windows
void SwitchLanguage();                      // to the other one, and remembers it

enum TextId
{
    TextNone,
    TextOtherLanguage,                      // the name of the language that the app does not speak at the moment
    TextClose, TextOk, TextCancel,

    // the window
    TextBrightness, TextContrast, TextColor, TextTone, TextRed, TextGreen, TextBlue, TextOther, TextSharpness, TextGamma, TextStandButton,
    TextFastResponse, TextReset, TextAutoAdjust, TextAsk, TextTogether, TextAllTogether, TextStart, TextLookAgain,
    TextModeText, TextModeInternet, TextModeGame, TextModeSport, TextModeMovie, TextModeDynamic, TextModeCustom,
    TextMagicBright, TextMagicColor, TextMagicOff, TextMagicFull, TextMagicIntelligent, TextMagicDemo,
    TextToneWarm, TextToneNormal, TextToneCool, TextToneCustom, TextGamma1, TextGamma2, TextGamma3,
    TextStandAuto, TextStandInput, TextStandFast,

    // the status bar
    TextMonitor, TextMonitorLeft, TextMonitorMiddle, TextMonitorRight, TextMonitorUpper, TextMonitorLower, TextMonitorNumber,
    TextBothMonitors, TextAllMonitors, TextAsking, TextNoAnswer, TextMagicLocks, TextDynamicLocks, TextNotAccepted, TextWorking,
    TextSaved, TextReady,

    // when there is no monitor
    TextLooking, TextOneMoment, TextTryingAgain, TextNotA971P, TextMoveWindow, TextNotFound, TextIsItOn, TextSilent, TextMaybeOff,

    // messages
    TextResetTitle, TextResetThis, TextResetBoth, TextResetAll, TextResetButton, TextStartFailed, TextAnswersNotSaved,
    TextOpen, TextHintTitle, TextHint,

    // installation
    TextInstall, TextReplace, TextGoBack, TextOtherBuild, TextSettingsStay, TextGoesTo, TextPermission, TextJustRun,
    TextInstallButton, TextReplaceButton, TextNotInstalled, TextNotStarted, TextErrorNumber, TextLink,

    // about Windows, see system.h
    TextRussianTitle, TextRussian, TextLanguageSettings, TextUntestedTitle, TextUntested, TextRun,

    TextCount
};

const wchar_t *T(TextId id);
