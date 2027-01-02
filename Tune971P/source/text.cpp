#include "text.h"
#include "resource.h"
#include "util.h"
#include <windows.h>

Language g_language = English;

void ChooseLanguage()
{
    // On a Russian Windows there is only the message that it is not supported
    WORD windows = PRIMARYLANGID(GetUserDefaultUILanguage());
    g_language = windows == LANG_UKRAINIAN || windows == LANG_RUSSIAN ? Ukrainian : English;
    if (g_config.language == English || g_config.language == Ukrainian)
        g_language = (Language)g_config.language;
}

void SwitchLanguage()
{
    g_language = g_language == English ? Ukrainian : English;
    g_config.language = g_language;
    SaveConfig();
}

struct Pair
{
    TextId id;
    const wchar_t *text[2];
};

static const Pair All[] = {
    { TextOtherLanguage,  { L"Українською", L"English" } },
    { TextClose,          { L"Close", L"Закрити" } },
    { TextOk,             { L"OK", L"Гаразд" } },
    { TextCancel,         { L"Cancel", L"Скасувати" } },

    { TextBrightness,     { L"Brightness", L"Яскравість" } },
    { TextContrast,       { L"Contrast", L"Контраст" } },
    { TextColor,          { L"Color", L"Колір" } },
    { TextTone,           { L"Color tone", L"Відтінок" } },
    { TextRed,            { L"Red", L"Червоний" } },
    { TextGreen,          { L"Green", L"Зелений" } },
    { TextBlue,           { L"Blue", L"Синій" } },
    { TextOther,          { L"Other", L"Інше" } },
    { TextSharpness,      { L"Sharpness", L"Різкість" } },
    { TextGamma,          { L"Gamma", L"Гама" } },
    { TextStandButton,    { L"Button on the stand", L"Кнопка на підставці" } },
    { TextFastResponse,   { L"Fast response (RTA)", L"Швидкий відгук (RTA)" } },
    { TextReset,          { L"Factory reset...", L"Скинути все..." } },
    { TextAutoAdjust,     { L"Auto adjust", L"Підлаштувати" } },
    { TextAsk,            { L"Ask the monitor...", L"Про монітор..." } },
    { TextTogether,       { L"Change both monitors together", L"Змінювати обидва монітори разом" } },
    { TextAllTogether,    { L"Change all 971P monitors together", L"Змінювати всі монітори 971P разом" } },
    { TextStart,          { L"Start with Windows, next to the clock", L"Запускати з Windows, біля годинника" } },
    { TextLookAgain,      { L"Look again", L"Шукати ще раз" } },

    // The monitor itself uses the same words where it has a Ukrainian menu
    { TextModeText,       { L"Text", L"Текст" } },
    { TextModeInternet,   { L"Internet", L"Інтернет" } },
    { TextModeGame,       { L"Game", L"Гра" } },
    { TextModeSport,      { L"Sport", L"Спорт" } },
    { TextModeMovie,      { L"Movie", L"Кіно" } },
    { TextModeDynamic,    { L"Dynamic", L"Динамічний" } },
    { TextModeCustom,     { L"Custom", L"Власний" } },
    { TextMagicBright,    { L"MagicBright", L"MagicBright" } },
    { TextMagicColor,     { L"MagicColor", L"MagicColor" } },
    { TextMagicOff,       { L"Off", L"Вимкнено" } },
    { TextMagicFull,      { L"Full", L"Повністю" } },
    { TextMagicIntelligent, { L"Intelligent", L"Вибірково" } },
    { TextMagicDemo,      { L"Demo, left half only", L"Демо, лише ліва половина" } },
    { TextToneWarm,       { L"Warm", L"Теплий" } },
    { TextToneNormal,     { L"Normal", L"Нормальний" } },
    { TextToneCool,       { L"Cool", L"Холодний" } },
    { TextToneCustom,     { L"Custom", L"Власний" } },
    { TextGamma1,         { L"Mode 1", L"Режим 1" } },
    { TextGamma2,         { L"Mode 2", L"Режим 2" } },
    { TextGamma3,         { L"Mode 3", L"Режим 3" } },
    { TextStandAuto,      { L"Auto adjust", L"Автоналаштування" } },
    { TextStandInput,     { L"Input", L"Вхід" } },
    { TextStandFast,      { L"Fast response", L"Швидкий відгук" } },

    { TextMonitor,        { L"Monitor", L"Монітор" } },
    { TextMonitorLeft,    { L"Left monitor", L"Лівий монітор" } },
    { TextMonitorMiddle,  { L"Middle monitor", L"Середній монітор" } },
    { TextMonitorRight,   { L"Right monitor", L"Правий монітор" } },
    { TextMonitorUpper,   { L"Upper monitor", L"Верхній монітор" } },
    { TextMonitorLower,   { L"Lower monitor", L"Нижній монітор" } },
    { TextMonitorNumber,  { L"Monitor %d", L"Монітор %d" } },
    { TextBothMonitors,   { L"Both monitors", L"Обидва монітори" } },
    { TextAllMonitors,    { L"All monitors", L"Усі монітори" } },
    { TextAsking,         { L"Asking, 30 seconds...", L"Питаю, 30 секунд..." } },
    { TextNoAnswer,       { L"No answer", L"Не відповідає" } },
    { TextMagicLocks,     { L"MagicColor locks it", L"Заважає MagicColor" } },
    { TextDynamicLocks,   { L"Dynamic locks it", L"Заважає «Динамічний»" } },
    { TextNotAccepted,    { L"Not accepted", L"Не прийнято" } },
    { TextWorking,        { L"Working...", L"Працюю..." } },
    { TextSaved,          { L"Saved in the monitor", L"Збережено в моніторі" } },
    { TextReady,          { L"Ready", L"Готово" } },

    { TextLooking,        { L"Looking for the 971P...", L"Шукаю 971P..." } },
    { TextOneMoment,      { L"One moment, please.", L"Зачекайте хвильку." } },
    { TextTryingAgain,    { L"No answer yet. Trying again, %d of %d.", L"Поки не відповідає. Пробую ще раз, %d з %d." } },
    { TextNotA971P,       { L"This monitor is not a 971P", L"Цей монітор – не 971P" } },
    { TextMoveWindow,     { L"Move this window to a 971P. It then shows the settings of that monitor.",
                            L"Перетягніть це вікно на 971P, і воно покаже налаштування того монітора." } },
    { TextNotFound,       { L"No 971P found", L"971P не знайдено" } },
    { TextIsItOn,         { L"Is it switched on and used by Windows? A monitor that is connected through a USB adapter cannot be reached.",
                            L"Чи він увімкнений і чи бачить його Windows? Через USB-перехідник зв'язку з монітором немає." } },
    { TextSilent,         { L"The 971P does not answer", L"971P не відповідає" } },
    { TextMaybeOff,       { L"It may be switched off. Otherwise the cable adapter or the graphics driver does not let the commands through.",
                            L"Можливо, він вимкнений. Якщо ні, то команди не пропускає перехідник або драйвер відеокарти." } },

    { TextResetTitle,     { L"Factory reset", L"Заводські налаштування" } },
    { TextResetThis,      { L"This monitor goes back to the settings from the factory. Your colors and your Custom mode are lost.",
                            L"Цей монітор повернеться до заводських налаштувань. Ваші кольори й режим «Власний» зникнуть." } },
    { TextResetBoth,      { L"Both monitors go back to the settings from the factory. Your colors and your Custom mode are lost.",
                            L"Обидва монітори повернуться до заводських налаштувань. Ваші кольори й режим «Власний» зникнуть." } },
    { TextResetAll,       { L"All monitors go back to the settings from the factory. Your colors and your Custom mode are lost.",
                            L"Усі монітори повернуться до заводських налаштувань. Ваші кольори й режим «Власний» зникнуть." } },
    { TextResetButton,    { L"Reset", L"Скинути" } },
    { TextStartFailed,    { L"Windows did not accept the start-up entry.", L"Windows не прийняла запис про автозапуск." } },
    { TextAnswersNotSaved, { L"The answers could not be saved.", L"Не вдалося зберегти відповіді." } },
    { TextOpen,           { L"Open", L"Відкрити" } },
    { TextHintTitle,      { L"Still running here", L"Програма працює тут" } },
    { TextHint,           { L"Click the icon to open the window. Right-click it to change the mode or to close the app.",
                            L"Клацніть піктограму, щоб відкрити вікно. Клацніть правою кнопкою, щоб змінити режим або закрити програму." } },

    { TextInstall,        { L"Install " APP_TITLE L" %ls?", L"Встановити " APP_TITLE L" %ls?" } },
    { TextReplace,        { L"Version %ls is installed. Replace it with the new version %ls?", L"Встановлено версію %ls. Замінити її новою версією %ls?" } },
    { TextGoBack,         { L"The newer version %ls is installed. Go back to version %ls?", L"Встановлено новішу версію %ls. Повернутися до версії %ls?" } },
    { TextOtherBuild,     { L"Another build of version %ls is installed. Replace it with this one?", L"Встановлено іншу збірку версії %ls. Замінити її цією?" } },
    { TextSettingsStay,   { L"Your settings stay.", L"Ваші налаштування збережуться." } },
    { TextGoesTo,         { L"It goes to %ls and runs from there.", L"Програма скопіюється в %ls і працюватиме звідти." } },
    { TextPermission,     { L" Windows will ask for administrator permission.", L" Windows попросить дозвіл адміністратора." } },
    { TextJustRun,        { L"Click Cancel to run the app without installing it.", L"Натисніть «Скасувати», щоб запустити програму без встановлення." } },
    { TextInstallButton,  { L"Install", L"Встановити" } },
    { TextReplaceButton,  { L"Replace", L"Замінити" } },
    { TextNotInstalled,   { L"The app was not installed. ", L"Програму не встановлено. " } },
    { TextNotStarted,     { L"The installed app did not start. ", L"Встановлена програма не запустилася. " } },
    { TextErrorNumber,    { L"Error %lu.", L"Помилка %lu." } },
    { TextLink,           { L"Shows and changes the settings of the Samsung 971P", L"Показує і змінює налаштування Samsung 971P" } },

    { TextRussianTitle,   { L"Windows in rusian is not supported", L"Windows російською не підтримується" } },
    { TextRussian,        { L"This app will not start while Windows is set to rusian. Change it to Ukrainian or any other language in three places:\n\n"
                            L"1. Windows display language\n"
                            L"2. Regional format\n"
                            L"3. System locale (language for non-Unicode programs)\n\n"
                            L"Then restart the PC and start the app again.",
                            L"Програма не запуститься, поки в Windows стоїть мова окупанта. Змініть її на українську або будь-яку іншу в трьох місцях:\n\n"
                            L"1. Мова інтерфейсу Windows\n"
                            L"2. Регіональний формат\n"
                            L"3. Системна локаль (мова для програм, що не підтримують Юнікод)\n\n"
                            L"Тоді перезавантажте комп'ютер і запустіть програму ще раз." } },
    { TextLanguageSettings, { L"Language settings", L"Налаштування мови" } },
    { TextUntestedTitle,  { L"This app has not been tested on this Windows", L"Програму не тестували на цій Windows" } },
    { TextUntested,       { L"It was made for 64-bit Windows 11, so there may be glitches here. By clicking Run you accept them.",
                            L"Її зроблено для 64-бітної Windows 11, тож тут можливі глюки. Натискаючи «Запустити», ви на це погоджуєтеся." } },
    { TextRun,            { L"Run", L"Запустити" } },
};

const wchar_t *T(TextId id)
{
    for (size_t i = 0; i < sizeof(All) / sizeof(All[0]); i++)
        if (All[i].id == id)
            return All[i].text[g_language];
    return L"";
}
