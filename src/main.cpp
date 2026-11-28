#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace {
    struct MacroEvent {
        std::uint64_t frame;
        int button;
        bool player2;
        bool down;
    };

    class MacroState {
    public:
        std::vector<MacroEvent> events;
        std::uint64_t frame = 0;
        std::size_t playbackIndex = 0;
        bool recording = false;
        bool playing = false;
        bool replayingInput = false;
        bool autoRestart = false;
        float speed = 1.f;
        PlayLayer* activeLayer = nullptr;

        void startRecording() {
            events.clear();
            frame = 0;
            playbackIndex = 0;
            recording = true;
            playing = false;
            log::info("[NOCTIS] Recording started");
        }

        void stop() {
            recording = false;
            playing = false;
            playbackIndex = 0;
            log::info("[NOCTIS] Stopped");
        }

        void startPlayback() {
            if (events.empty()) {
                Notification::create("NOCTIS: macro is empty", NotificationIcon::Warning)->show();
                return;
            }
            recording = false;
            playing = true;
            frame = 0;
            playbackIndex = 0;
            log::info("[NOCTIS] Playback started ({} events)", events.size());
        }

        void record(int button, bool player2, bool down) {
            if (recording && !replayingInput) {
                events.push_back({ frame, button, player2, down });
            }
        }

        void update(PlayLayer* layer) {
            activeLayer = layer;
            if (recording) {
                ++frame;
                return;
            }
            if (!playing) return;

            // Process all events scheduled for this simulation frame.
            while (playbackIndex < events.size() && events[playbackIndex].frame <= frame) {
                auto const event = events[playbackIndex++];
                replayingInput = true;
                auto button = static_cast<PlayerButton>(event.button);
                if (event.down) layer->pushButton(button, event.player2);
                else layer->releaseButton(button, event.player2);
                replayingInput = false;
            }

            ++frame;
            if (playbackIndex >= events.size()) {
                if (autoRestart) {
                    // Loop the recorded input sequence. This is a macro loop,
                    // not an automatic retry after a death.
                    frame = 0;
                    playbackIndex = 0;
                } else {
                    playing = false;
                    log::info("[NOCTIS] Playback finished");
                }
            }
        }

        std::filesystem::path filePath() const {
            return Mod::get()->getSaveDir() / "noctis_macro.txt";
        }

        bool save() const {
            std::ofstream file(filePath());
            if (!file) return false;
            file << "NOCTIS_MACRO 1\n";
            for (auto const& e : events) {
                file << e.frame << ' ' << e.button << ' '
                     << (e.player2 ? 1 : 0) << ' ' << (e.down ? 1 : 0) << '\n';
            }
            return file.good();
        }

        bool load() {
            std::ifstream file(filePath());
            if (!file) return false;

            std::string header;
            std::getline(file, header);
            if (header != "NOCTIS_MACRO 1") return false;

            std::vector<MacroEvent> loaded;
            MacroEvent event{};
            int player2 = 0, down = 0;
            while (file >> event.frame >> event.button >> player2 >> down) {
                event.player2 = player2 != 0;
                event.down = down != 0;
                loaded.push_back(event);
            }
            if (!file.eof()) return false;

            events = std::move(loaded);
            recording = playing = false;
            frame = playbackIndex = 0;
            return true;
        }

        void changeSpeed(float delta) {
            speed = std::clamp(speed + delta, 0.1f, 10.f);
            // This changes the Cocos scheduler scale globally while the mod is active.
            CCDirector::sharedDirector()->getScheduler()->setTimeScale(speed);
            Notification::create(
                fmt::format("NOCTIS speed: {:.1f}x", speed),
                NotificationIcon::Info
            )->show();
        }
    };

    MacroState g_state;

    void showStatus(char const* message) {
        Notification::create(message, NotificationIcon::Info)->show();
    }
}

$modify(NoctisPlayLayer, PlayLayer) {
    void update(float dt) {
        PlayLayer::update(dt);
        g_state.update(this);
    }

    void pushButton(PlayerButton button, bool player2) {
        if (!g_state.replayingInput) {
            g_state.record(static_cast<int>(button), player2, true);
        }
        PlayLayer::pushButton(button, player2);
    }

    void releaseButton(PlayerButton button, bool player2) {
        if (!g_state.replayingInput) {
            g_state.record(static_cast<int>(button), player2, false);
        }
        PlayLayer::releaseButton(button, player2);
    }
};

$modify(NoctisPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto menu = CCMenu::create();
        menu->setID("noctis-controls-menu");
        menu->setPosition({ getContentSize().width / 2.f, 24.f });

        auto addButton = [this, menu](char const* title, SEL_MenuHandler callback) {
            auto label = CCLabelBMFont::create(title, "bigFont.fnt");
            label->setScale(0.38f);
            auto item = CCMenuItemLabel::create(label, this, callback);
            menu->addChild(item);
        };

        addButton("REC", menu_selector(NoctisPauseLayer::onNoctisRecord));
        addButton("PLAY", menu_selector(NoctisPauseLayer::onNoctisPlay));
        addButton("STOP", menu_selector(NoctisPauseLayer::onNoctisStop));
        addButton("SAVE", menu_selector(NoctisPauseLayer::onNoctisSave));
        addButton("LOAD", menu_selector(NoctisPauseLayer::onNoctisLoad));
        addButton("SPD-", menu_selector(NoctisPauseLayer::onNoctisSpeedDown));
        addButton("SPD+", menu_selector(NoctisPauseLayer::onNoctisSpeedUp));
        addButton("LOOP", menu_selector(NoctisPauseLayer::onNoctisLoop));
        menu->alignItemsHorizontallyWithPadding(7.f);
        this->addChild(menu, 100);
    }

    void onNoctisRecord(CCObject*) {
        g_state.startRecording();
        showStatus("NOCTIS: recording");
    }

    void onNoctisPlay(CCObject*) {
        g_state.startPlayback();
        showStatus("NOCTIS: playback");
    }

    void onNoctisStop(CCObject*) {
        g_state.stop();
        showStatus("NOCTIS: stopped");
    }

    void onNoctisSave(CCObject*) {
        showStatus(g_state.save() ? "NOCTIS: macro saved" : "NOCTIS: save failed");
    }

    void onNoctisLoad(CCObject*) {
        showStatus(g_state.load() ? "NOCTIS: macro loaded" : "NOCTIS: load failed");
    }

    void onNoctisSpeedDown(CCObject*) {
        g_state.changeSpeed(-0.1f);
    }

    void onNoctisSpeedUp(CCObject*) {
        g_state.changeSpeed(0.1f);
    }

    void onNoctisLoop(CCObject*) {
        g_state.autoRestart = !g_state.autoRestart;
        showStatus(g_state.autoRestart ? "NOCTIS: macro loop ON" : "NOCTIS: macro loop OFF");
    }
};
