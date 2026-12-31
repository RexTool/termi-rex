#include "component/mascot.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace termi_rex::component {

MascotController::MascotController(core::MascotConfig config)
    : config_(std::move(config)) {
    if (!config_.enabled) {
        mood_ = MascotMood::Hidden;
    }
}

void MascotController::configure(core::MascotConfig config) {
    config_ = std::move(config);
    if (!config_.enabled) {
        mood_ = MascotMood::Hidden;
    } else if (mood_ == MascotMood::Hidden) {
        mood_ = MascotMood::Roaming;
    }
}

void MascotController::hop(double impulse) {
    if (y_ <= 0.05) {
        vy_ = impulse;
    }
}

void MascotController::tick(int terminalWidth) {
    if (!isVisible()) return;

    ++animFrame_;
    bobPhase_ += 0.35;

    // Natural eye-blink cycle.
    if (blinkTicksRemaining_ > 0) {
        --blinkTicksRemaining_;
    } else if (--nextBlinkIn_ <= 0) {
        blinkTicksRemaining_ = 2;
        nextBlinkIn_ = 22 + (animFrame_ % 17);
    }

    if (speechTicksRemaining_ > 0) {
        --speechTicksRemaining_;
        if (speechTicksRemaining_ == 0 &&
            mood_ != MascotMood::Thinking &&
            mood_ != MascotMood::Speaking) {
            speech_.clear();
            if (mood_ == MascotMood::Happy) {
                mood_ = paused_ ? MascotMood::Sleeping : MascotMood::Roaming;
            }
        }
    }

    // Vertical hop + gravity physics.
    if (y_ > 0.0 || vy_ != 0.0) {
        y_ += vy_;
        vy_ -= 0.28;
        if (y_ <= 0.0) {
            y_ = 0.0;
            vy_ = 0.0;
        }
    }

    if (mood_ == MascotMood::Thinking || mood_ == MascotMood::Speaking) {
        vx_ *= 0.6;
        return;
    }

    if (paused_) {
        vx_ *= 0.5;
        mood_ = MascotMood::Sleeping;
        return;
    }

    if (pauseTicksRemaining_ > 0) {
        --pauseTicksRemaining_;
        vx_ += (0.0 - vx_) * 0.35;
        x_ += vx_;
        if (pauseTicksRemaining_ == 0) {
            mood_ = MascotMood::Roaming;
            targetVx_ = 0.52 * static_cast<double>(direction_);
            idleCountdown_ = 32 + (animFrame_ % 24);
        }
        return;
    }

    mood_ = MascotMood::Roaming;
    const int spriteWidth = currentSprite().width;
    const double maxPos = static_cast<double>(std::max(0, terminalWidth - spriteWidth - 2));

    if (maxPos <= 0.0) {
        x_ = 0.0;
        vx_ = 0.0;
        return;
    }

    // Smooth acceleration toward target velocity.
    targetVx_ = 0.55 * static_cast<double>(direction_);
    vx_ += (targetVx_ - vx_) * 0.25;
    x_ += vx_;
    stepPhase_ += std::abs(vx_) * 1.35;

    if (x_ >= maxPos) {
        x_ = maxPos;
        direction_ = -1;
        vx_ = -0.2;
        hop(0.55);
    } else if (x_ <= 0.0) {
        x_ = 0.0;
        direction_ = 1;
        vx_ = 0.2;
        hop(0.55);
    }

    if (--idleCountdown_ <= 0) {
        pauseTicksRemaining_ = 10 + (animFrame_ % 8);
        mood_ = MascotMood::Idle;
    }
}

void MascotController::setThinking(bool thinking) {
    if (thinking) {
        if (config_.enabled) {
            mood_ = MascotMood::Thinking;
            speech_.clear();
            speechTicksRemaining_ = 0;
        }
    } else if (mood_ == MascotMood::Thinking) {
        mood_ = paused_ ? MascotMood::Sleeping : MascotMood::Roaming;
    }
}

void MascotController::setSpeaking(bool speaking) {
    if (speaking) {
        if (config_.enabled) {
            mood_ = MascotMood::Speaking;
            speech_.clear();
            speechTicksRemaining_ = 0;
            hop(0.5);
        }
    } else if (mood_ == MascotMood::Speaking) {
        mood_ = paused_ ? MascotMood::Sleeping : MascotMood::Roaming;
    }
}

void MascotController::pet() {
    if (!config_.enabled) return;
    mood_ = MascotMood::Happy;
    hop(0.95);
    say("*happy 3D dino hop!*", 26);
}

void MascotController::pause() {
    paused_ = true;
    if (mood_ != MascotMood::Hidden &&
        mood_ != MascotMood::Thinking &&
        mood_ != MascotMood::Speaking) {
        mood_ = MascotMood::Sleeping;
    }
}

void MascotController::resume() {
    paused_ = false;
    if (config_.enabled &&
        mood_ != MascotMood::Thinking &&
        mood_ != MascotMood::Speaking) {
        mood_ = MascotMood::Roaming;
    }
}

void MascotController::hide() {
    mood_ = MascotMood::Hidden;
}

void MascotController::show() {
    config_.enabled = true;
    mood_ = paused_ ? MascotMood::Sleeping : MascotMood::Roaming;
}

void MascotController::say(std::string message, int ttlTicks) {
    speech_ = std::move(message);
    speechTicksRemaining_ = ttlTicks;
}

void MascotController::reactToCommand(core::CommandAction action, std::string_view detail) {
    if (!isVisible()) return;
    switch (action) {
        case core::CommandAction::Write:
        case core::CommandAction::WriteQuit:
            mood_ = MascotMood::Happy;
            hop(0.75);
            say("Saved!", 22);
            break;
        case core::CommandAction::GotoLine:
            say(detail.empty() ? "Jumped!" : ("Line " + std::string(detail)), 16);
            break;
        case core::CommandAction::SearchNotes:
            say("Scanning notes...", 18);
            break;
        case core::CommandAction::ImportFile:
        case core::CommandAction::ExportFile:
            mood_ = MascotMood::Happy;
            hop(0.65);
            say(std::string(detail), 22);
            break;
        case core::CommandAction::Help:
            if (!config_.idlePhrases.empty()) {
                say(config_.idlePhrases[phraseIndex_ % config_.idlePhrases.size()], 28);
                ++phraseIndex_;
            }
            break;
        default:
            break;
    }
}

MascotSprite MascotController::currentSprite() const {
    const bool stepA = (static_cast<int>(stepPhase_) % 2) == 0;
    const bool pulse = (animFrame_ % 4) < 2;
    const bool blink = blinkTicksRemaining_ > 0;
    const bool lifted = y_ > 0.35;

    if (config_.style == "compact") {
        if (mood_ == MascotMood::Thinking) {
            return {"", pulse ? "~(?o>" : "~(o?>", "", " ░▒░ ", 5, lifted};
        }
        if (mood_ == MascotMood::Speaking) {
            return {"", pulse ? "~(o>) )" : "~(o>))", "", " ░▒░ ", 7, lifted};
        }
        if (mood_ == MascotMood::Happy) {
            return {"", "~(^o^)", "", " ░▒░ ", 6, lifted};
        }
        if (mood_ == MascotMood::Sleeping) {
            return {"", "~(-_-)", "", " ░▒░ ", 6, lifted};
        }
        if (direction_ >= 0) {
            return {"", stepA ? "~(_o>" : "~(_o)", "", " ░▒░ ", 5, lifted};
        }
        return {"", stepA ? "<o_)~" : "(o_)~", "", " ░▒░ ", 5, lifted};
    }

    // 3D-shaded Unicode-block Rex sprite (constant 10-column footprint).
    std::string eye = blink ? "━" : "◉";
    if (mood_ == MascotMood::Happy) eye = "^";
    else if (mood_ == MascotMood::Sleeping) eye = "-";
    else if (mood_ == MascotMood::Thinking) eye = "◎";

    const std::string shadow = lifted ? "   ░▒▒░   " : " ░▒▓▓▓▓▒░ ";

    if (mood_ == MascotMood::Thinking) {
        return {
            pulse ? "  ✦ ▄███▄ " : "  ✧ ▄███▄ ",
            "▄  ▐█" + eye + "███▀",
            "▀████▀█▀█ ",
            shadow,
            10,
            lifted,
        };
    }

    if (mood_ == MascotMood::Speaking) {
        const std::string wave = pulse ? ")" : "»";
        return {
            "    ▄███▄" + wave,
            "▄  ▐█" + eye + "███▀" + wave,
            "▀████▀█▀█ ",
            shadow,
            10,
            lifted,
        };
    }

    if (mood_ == MascotMood::Sleeping) {
        return {
            pulse ? " z  ▄███▄ " : " Z  ▄███▄ ",
            "▄  ▐█-███▄",
            "▀████████ ",
            " ░▒▓▓▓▓▒░ ",
            10,
            false,
        };
    }

    if (direction_ >= 0) {
        const std::string legs = (std::abs(vx_) < 0.12)
                                     ? "▀████▀█▀█ "
                                     : (stepA ? "▀████▀█▄▀ " : "▀████▀▄█▄ ");
        return {
            "    ▄███▄ ",
            "▄  ▐█" + eye + "███▀",
            legs,
            shadow,
            10,
            lifted,
        };
    }

    const std::string legsLeft = (std::abs(vx_) < 0.12)
                                     ? " █▀█▀████▀"
                                     : (stepA ? " ▀▄█▀████▀" : " ▄█▄▀████▀");
    return {
        " ▄███▄    ",
        "▀███" + eye + "█▌  ▄",
        legsLeft,
        shadow,
        10,
        lifted,
    };
}

ftxui::Element MascotController::render(int terminalWidth) const {
    using namespace ftxui;

    if (!isVisible()) {
        return text("");
    }

    const int width = std::max(28, terminalWidth);
    const MascotSprite sprite = currentSprite();
    const int pos = std::clamp(position(), 0, std::max(0, width - sprite.width - 2));

    std::string speechBubble;
    if (!speech_.empty()) {
        speechBubble = " ◈ " + config_.name + ": " + speech_ + " ";
    } else if (mood_ == MascotMood::Thinking) {
        speechBubble = " ◈ " + config_.name + ": thinking... ";
    } else if (mood_ == MascotMood::Speaking) {
        speechBubble = " ◈ " + config_.name + ": speaking ♪ ";
    }

    const int bubbleWidth = static_cast<int>(speechBubble.size());
    const bool placeLeft =
        !speechBubble.empty() &&
        (pos + sprite.width + bubbleWidth >= width - 2) &&
        (pos >= bubbleWidth + 1);

    const Color headColor = Color::RGB(110, 231, 183);   // Mint highlight
    const Color bodyColor = Color::RGB(16, 185, 129);    // Emerald 3D midtone
    const Color legColor = Color::RGB(5, 150, 105);      // Deep teal-green shade
    const Color shadowColor = Color::RGB(71, 85, 105);   // Slate ground shadow
    const Color bubbleColor = (mood_ == MascotMood::Thinking)
                                  ? Color::RGB(192, 132, 252)
                                  : Color::RGB(56, 189, 248);

    if (sprite.headLine.empty()) {
        Elements row;
        if (pos > 0) row.push_back(text(std::string(static_cast<std::size_t>(pos), ' ')));
        row.push_back(text(sprite.bodyLine) | bold | color(headColor));
        if (!speechBubble.empty()) {
            row.push_back(text(speechBubble) | color(bubbleColor));
        }
        return hbox(std::move(row));
    }

    auto makeRow = [&](const std::string& line, Color fg, bool isBold, bool attachBubble) -> Element {
        Elements parts;
        if (attachBubble && !speechBubble.empty()) {
            if (placeLeft) {
                const int leftPad = std::max(0, pos - bubbleWidth);
                if (leftPad > 0) parts.push_back(text(std::string(static_cast<std::size_t>(leftPad), ' ')));
                parts.push_back(text(speechBubble) | color(bubbleColor));
                Element sp = text(line) | color(fg);
                if (isBold) sp = sp | bold;
                parts.push_back(std::move(sp));
            } else {
                if (pos > 0) parts.push_back(text(std::string(static_cast<std::size_t>(pos), ' ')));
                Element sp = text(line) | color(fg);
                if (isBold) sp = sp | bold;
                parts.push_back(std::move(sp));
                parts.push_back(text(speechBubble) | color(bubbleColor));
            }
        } else {
            if (pos > 0) parts.push_back(text(std::string(static_cast<std::size_t>(pos), ' ')));
            Element sp = text(line) | color(fg);
            if (isBold) sp = sp | bold;
            parts.push_back(std::move(sp));
        }
        return hbox(std::move(parts));
    };

    Elements rows;
    if (!sprite.lifted) {
        rows.push_back(text(""));
    }
    rows.push_back(makeRow(sprite.headLine, headColor, true, true));
    rows.push_back(makeRow(sprite.bodyLine, bodyColor, true, false));
    rows.push_back(makeRow(sprite.legsLine, legColor, false, false));
    if (sprite.lifted) {
        rows.push_back(text(""));
    }
    rows.push_back(makeRow(sprite.shadowLine, shadowColor, false, false));

    return vbox(std::move(rows));
}

}  // namespace termi_rex::component
