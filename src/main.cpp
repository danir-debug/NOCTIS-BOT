// ============================================================================
//  NOCTIS BOT — макро-рекордер и showcase-бот для Geometry Dash
//  Цель: Geode SDK v5/v6 (проверено по заголовкам v6.0.0), GD 2.2091+
//  Платформы: Windows, Android64
// ============================================================================

#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <cstddef>
#include <cstdio>
#include <vector>

using namespace geode;
using namespace cocos2d;

// ----------------------------------------------------------------------------
// Глобальное состояние бота
// ----------------------------------------------------------------------------

namespace {

    // Одно записанное действие, привязанное к тику физики (240 тиков/сек).
    // step   — номер физического шага GJBaseGameLayer::m_currentStep;
    // button — идентификатор кнопки/входа;
    // player — 1 = игрок 1, 0 = игрок 2 (флаг isPlayer1 из handleButton);
    // push   — true = нажатие, false = отпускание.
    struct MacroAction {
        int step;
        int button;
        int player;
        bool push;
    };

    std::vector<MacroAction> g_macro;   // записанный макрос
    std::size_t g_playIndex = 0;        // текущая позиция воспроизведения
    bool g_recording  = false;          // включена запись
    bool g_playing    = false;          // включено воспроизведение
    bool g_resetting  = false;          // уровень перезапускается — ввод не пишем
    int  g_speedTenths = 10;            // скорость speedhack, ×10 (10 = 1.0x)

    float noctisSpeed() {
        return g_speedTenths / 10.0f;
    }

    void noctisApplySpeed() {
        CCScheduler::get()->setTimeScale(noctisSpeed());
    }
}

// ----------------------------------------------------------------------------
// Окно бота (тёмная тема, компактный центрированный макет)
// ----------------------------------------------------------------------------

class NoctisPopup : public geode::Popup {
protected:
    CCMenuItemToggler* m_recordToggle  = nullptr;
    CCMenuItemToggler* m_playToggle    = nullptr;
    CCLabelBMFont*     m_speedLabel    = nullptr;
    CCLabelBMFont*     m_actionsLabel  = nullptr;

    static inline NoctisPopup* s_active = nullptr;

public:
    static NoctisPopup* create() {
        auto ret = new NoctisPopup();
        if (ret->init(280.0f, 200.0f, "GJ_square05.png")) {
            ret->setupContent();
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    // Обновить счётчик действий, если окно открыто (вызывается из хуков).
    static void refreshCounter() {
        if (s_active) s_active->updateLabels();
    }

protected:
    ~NoctisPopup() {
        if (s_active == this) s_active = nullptr;
    }

    void setupContent() {
        s_active = this;

        float const w = m_mainLayer->getContentSize().width;
        float const h = m_mainLayer->getContentSize().height;

        // Тёмный оттенок поверх подложки (чёрный/тёмно-серый фон).
        auto shade = CCLayerColor::create(ccc4(0, 0, 0, 110), w, h);
        m_mainLayer->addChild(shade);

        // Заголовок.
        auto title = CCLabelBMFont::create("NOCTIS BOT", "bigFont.fnt");
        title->setScale(0.6f);
        title->setPosition({ w / 2.0f, h - 24.0f });
        title->setColor(ccc3(235, 235, 245));
        m_mainLayer->addChild(title);

        // Подписи переключателей (выровнены по правому краю).
        auto recordLabel = CCLabelBMFont::create("Record", "bigFont.fnt");
        recordLabel->setScale(0.45f);
        recordLabel->setAnchorPoint({ 1.0f, 0.5f });
        recordLabel->setPosition({ 150.0f, h - 62.0f });
        recordLabel->setColor(ccc3(255, 110, 110));
        m_mainLayer->addChild(recordLabel);

        auto playLabel = CCLabelBMFont::create("Play", "bigFont.fnt");
        playLabel->setScale(0.45f);
        playLabel->setAnchorPoint({ 1.0f, 0.5f });
        playLabel->setPosition({ 150.0f, h - 94.0f });
        playLabel->setColor(ccc3(110, 255, 140));
        m_mainLayer->addChild(playLabel);

        // Меню: переключатели, кнопки скорости и Clear.
        auto menu = CCMenu::create();
        menu->setPosition({ 0.0f, 0.0f });
        m_mainLayer->addChild(menu);

        m_recordToggle = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(NoctisPopup::onRecordToggle), 0.7f);
        m_recordToggle->setPosition({ 185.0f, h - 62.0f });
        menu->addChild(m_recordToggle);

        m_playToggle = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(NoctisPopup::onPlayToggle), 0.7f);
        m_playToggle->setPosition({ 185.0f, h - 94.0f });
        menu->addChild(m_playToggle);

        // Управление скоростью: -0.1x / значение / +0.1x.
        auto downSpr = CCSprite::create("GJ_button_04.png");
        downSpr->setScale(0.5f);
        auto downText = CCLabelBMFont::create("-0.1x", "bigFont.fnt");
        downText->setScale(0.38f);
        downText->setPosition({ downSpr->getContentSize().width / 2.0f,
                                downSpr->getContentSize().height / 2.0f });
        downSpr->addChild(downText);
        auto downItem = CCMenuItemSpriteExtra::create(
            downSpr, this, menu_selector(NoctisPopup::onSpeedDown));
        downItem->setPosition({ 75.0f, h - 130.0f });
        menu->addChild(downItem);

        m_speedLabel = CCLabelBMFont::create("1.0x", "goldFont.fnt");
        m_speedLabel->setScale(0.55f);
        m_speedLabel->setPosition({ 140.0f, h - 130.0f });
        m_mainLayer->addChild(m_speedLabel);

        auto upSpr = CCSprite::create("GJ_button_04.png");
        upSpr->setScale(0.5f);
        auto upText = CCLabelBMFont::create("+0.1x", "bigFont.fnt");
        upText->setScale(0.38f);
        upText->setPosition({ upSpr->getContentSize().width / 2.0f,
                              upSpr->getContentSize().height / 2.0f });
        upSpr->addChild(upText);
        auto upItem = CCMenuItemSpriteExtra::create(
            upSpr, this, menu_selector(NoctisPopup::onSpeedUp));
        upItem->setPosition({ 205.0f, h - 130.0f });
        menu->addChild(upItem);

        // Счётчик записанных действий + кнопка Clear.
        m_actionsLabel = CCLabelBMFont::create("Actions: 0", "bigFont.fnt");
        m_actionsLabel->setScale(0.45f);
        m_actionsLabel->setPosition({ 105.0f, h - 162.0f });
        m_actionsLabel->setColor(ccc3(200, 200, 210));
        m_mainLayer->addChild(m_actionsLabel);

        auto clearSpr = CCSprite::create("GJ_button_04.png");
        clearSpr->setScale(0.5f);
        auto clearText = CCLabelBMFont::create("Clear", "bigFont.fnt");
        clearText->setScale(0.38f);
        clearText->setPosition({ clearSpr->getContentSize().width / 2.0f,
                                 clearSpr->getContentSize().height / 2.0f });
        clearSpr->addChild(clearText);
        auto clearItem = CCMenuItemSpriteExtra::create(
            clearSpr, this, menu_selector(NoctisPopup::onClear));
        clearItem->setPosition({ 195.0f, h - 162.0f });
        menu->addChild(clearItem);

        this->syncToggles();
    }

    void updateLabels() {
        if (m_speedLabel) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.1fx", noctisSpeed());
            m_speedLabel->setString(buf);
        }
        if (m_actionsLabel) {
            m_actionsLabel->setString(
                CCString::createWithFormat("Actions: %d", static_cast<int>(g_macro.size()))
                    ->getCString());
        }
        if (m_recordToggle) m_recordToggle->toggle(g_recording);
        if (m_playToggle)   m_playToggle->toggle(g_playing);
    }

    void syncToggles() {
        this->updateLabels();
    }

    void setSpeedTenths(int tenths) {
        if (tenths < 1)   tenths = 1;     // минимум 0.1x
        if (tenths > 100) tenths = 100;   // максимум 10.0x
        g_speedTenths = tenths;
        noctisApplySpeed();
        this->updateLabels();
    }

    void onRecordToggle(CCObject* sender) {
        g_recording = !g_recording;
        if (g_recording) {
            // Запись взаимоисключающа с воспроизведением и начинается с нуля.
            g_playing = false;
            g_macro.clear();
            g_playIndex = 0;
        }
        this->updateLabels();
    }

    void onPlayToggle(CCObject* sender) {
        bool want = !g_playing;
        if (want && g_macro.empty()) want = false; // нечего воспроизводить
        g_playing = want;
        if (g_playing) {
            g_recording = false;
            g_playIndex = 0;
        }
        this->updateLabels();
    }

    void onSpeedDown(CCObject* sender) {
        this->setSpeedTenths(g_speedTenths - 1);
    }

    void onSpeedUp(CCObject* sender) {
        this->setSpeedTenths(g_speedTenths + 1);
    }

    void onClear(CCObject* sender) {
        g_macro.clear();
        g_playIndex = 0;
        this->updateLabels();
    }
};

// ----------------------------------------------------------------------------
// Точная запись/воспроизведение по физическим шагам (GJBaseGameLayer)
// ----------------------------------------------------------------------------

class $modify(NoctisBaseGameLayer, GJBaseGameLayer) {
    // processCommands вызывается на каждом тике физики. После оригинала
    // доигрываем все действия макроса, привязанные к текущему тику.
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);

        if (!g_playing || g_macro.empty()) return;

        int const step = this->m_currentStep;

        // Пропускаем устаревшие действия (после рестарта с чекпоинта и т.п.).
        while (g_playIndex < g_macro.size() && g_macro[g_playIndex].step < step) {
            ++g_playIndex;
        }
        // Воспроизводим все действия, привязанные к текущему тику.
        while (g_playIndex < g_macro.size() && g_macro[g_playIndex].step == step) {
            MacroAction const& action = g_macro[g_playIndex];
            GJBaseGameLayer::handleButton(action.push, action.button, action.player == 1);
            ++g_playIndex;
        }
    }

    // Все нажатия/отпускания в игре проходят через handleButton — пишем их.
    void handleButton(bool down, int button, bool isPlayer1) {
        GJBaseGameLayer::handleButton(down, button, isPlayer1);

        if (g_recording && !g_playing && !g_resetting) {
            MacroAction action;
            action.step   = this->m_currentStep;
            action.button = button;
            action.player = isPlayer1 ? 1 : 0;
            action.push   = down;
            g_macro.push_back(action);
            NoctisPopup::refreshCounter();
        }
    }
};

// ----------------------------------------------------------------------------
// PlayLayer: кнопка-иконка в правом верхнем углу, скорость, resetLevel
// ----------------------------------------------------------------------------

class $modify(NoctisPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        // Применяем выбранную скорость к новой сессии уровня.
        noctisApplySpeed();

        // Маленькая полупрозрачная иконка в правом верхнем углу (удобно жать с телефона).
        auto winSize = CCDirector::get()->getWinSize();

        auto icon = CCSprite::create("GJ_button_04.png");
        icon->setOpacity(150);
        icon->setScale(0.35f);
        auto iconText = CCLabelBMFont::create("BOT", "bigFont.fnt");
        iconText->setScale(0.28f);
        iconText->setPosition({ icon->getContentSize().width / 2.0f,
                                icon->getContentSize().height / 2.0f });
        icon->addChild(iconText);

        auto menu = CCMenu::create();
        menu->setPosition({ 0.0f, 0.0f });
        auto item = CCMenuItemSpriteExtra::create(
            icon, this, menu_selector(NoctisPlayLayer::onNoctisButton));
        item->setPosition({ winSize.width - 55.0f, winSize.height - 27.0f });
        menu->addChild(item);
        this->m_uiLayer->addChild(menu, 100);

        return true;
    }

    void onNoctisButton(CCObject* sender) {
        if (!m_isPaused) {
            this->pauseGame(true);
        }
        NoctisPopup::create()->show();
    }

    void resetLevel() {
        // Перед перезапуском: при записи очищаем макрос и начинаем заново.
        g_resetting = true;
        if (g_recording) {
            g_macro.clear();
            g_playIndex = 0;
        }
        PlayLayer::resetLevel();
        g_resetting = false;
        // При воспроизведении рестарт всегда проигрывает макрос с начала.
        if (g_playing) {
            g_playIndex = 0;
        }
        NoctisPopup::refreshCounter();
    }
};

// ----------------------------------------------------------------------------
// PauseLayer: кнопка открытия окна бота в меню паузы
// ----------------------------------------------------------------------------

class $modify(NoctisPauseLayer, PauseLayer) {
    // customSetup вызывается после полной инициализации PauseLayer
    // (у init(bool) на Windows inline-реализация, поэтому хук тут надёжнее).
    void customSetup() {
        PauseLayer::customSetup();

        auto winSize = CCDirector::get()->getWinSize();

        auto spr = CCSprite::create("GJ_button_04.png");
        spr->setScale(0.5f);
        auto text = CCLabelBMFont::create("NOCTIS", "bigFont.fnt");
        text->setScale(0.30f);
        text->setPosition({ spr->getContentSize().width / 2.0f,
                            spr->getContentSize().height / 2.0f });
        spr->addChild(text);

        auto menu = CCMenu::create();
        menu->setPosition({ 0.0f, 0.0f });
        auto item = CCMenuItemSpriteExtra::create(
            spr, this, menu_selector(NoctisPauseLayer::onNoctisButton));
        item->setPosition({ winSize.width / 2.0f - 170.0f,
                            winSize.height / 2.0f - 60.0f });
        menu->addChild(item);
        this->addChild(menu, 100);
    }

    void onNoctisButton(CCObject* sender) {
        NoctisPopup::create()->show();
    }
};

// ----------------------------------------------------------------------------
// MenuLayer: при выходе в главное меню возвращаем обычную скорость
// ----------------------------------------------------------------------------

class $modify(NoctisMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        if (g_speedTenths != 10) {
            g_speedTenths = 10;
            noctisApplySpeed();
        }
        return true;
    }
};
