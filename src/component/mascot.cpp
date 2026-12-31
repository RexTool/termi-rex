#include "component/mascot.hpp"

#include <ftxui/screen/string.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <utility>

namespace termi_rex::component {

namespace {

constexpr std::array<const char*, 10> kQuotesOfTheDay = {
    "\"Small notes compound into big ideas.\"",
    "\"Write clearly today; future-you will thank you.\"",
    "\"Simplicity is the soul of fast tools.\"",
    "\"Capture first, organize second, ship third.\"",
    "\"Even a T-Rex started with a single line.\"",
    "\"Good docs are a gift to your tomorrow self.\"",
    "\"Focus on one buffer, finish one thought.\"",
    "\"Tip: press gt / gT to hop between open tabs!\"",
    "\"Tip: :rex roar or :rex wave for a dino flex!\"",
    "\"Tip: try :setup anytime to tweak AI & voice.\"",
};

}  // namespace

MascotController::MascotController(core::MascotConfig config)
    : config_(std::move(config)),
      rng_(static_cast<std::mt19937::result_type>(std::time(nullptr) ^ 0x5EED1234)) {
    if (!config_.enabled) {
        mood_ = MascotMood::Hidden;
    }
    const std::time_t now = std::time(nullptr);
    quoteIndex_ = static_cast<std::size_t>((now / 86400) % static_cast<std::time_t>(kQuotesOfTheDay.size()));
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

void MascotController::pickNextWanderTarget(int maxPos) {
    if (maxPos <= 2) {
        targetX_ = 0.0;
        return;
    }
    std::uniform_int_distribution<int> posDist(0, maxPos);
    std::uniform_real_distribution<double> speedDist(0.38, 0.92);
    int candidate = posDist(rng_);
    if (std::abs(candidate - position()) < std::min(6, maxPos / 2)) {
        candidate = (position() < maxPos / 2) ? maxPos : 0;
    }
    targetX_ = static_cast<double>(candidate);
    cruiseSpeed_ = speedDist(rng_);
    direction_ = (targetX_ >= x_) ? 1 : -1;
}

void MascotController::triggerRandomGesture() {
    std::uniform_int_distribution<int> dist(0, 6);
    switch (dist(rng_)) {
        case 0:
            gesture_ = MascotGesture::Wave;
            gestureTicksRemaining_ = 14;
            say("rawr! hi!", 18);
            break;
        case 1:
            gesture_ = MascotGesture::Roar;
            gestureTicksRemaining_ = 12;
            hop(0.75);
            say("RAWR!", 16);
            break;
        case 2:
            gesture_ = MascotGesture::TailWag;
            gestureTicksRemaining_ = 18;
            break;
        case 3:
            gesture_ = MascotGesture::LookAround;
            gestureTicksRemaining_ = 16;
            direction_ = -direction_;
            break;
        case 4:
            gesture_ = MascotGesture::Sniff;
            gestureTicksRemaining_ = 14;
            say("*sniffs notes*", 18);
            break;
        case 5:
            gesture_ = MascotGesture::None;
            pendingHops_ = 1;
            hop(0.85);
            break;
        default:
            showQuoteOfTheDay();
            break;
    }
    std::uniform_int_distribution<int> nextDist(28, 64);
    nextGestureIn_ = nextDist(rng_);
}

std::string MascotController::quoteOfTheDay(std::size_t indexOffset) const {
    const std::size_t idx = (quoteIndex_ + indexOffset) % kQuotesOfTheDay.size();
    return kQuotesOfTheDay[idx];
}

void MascotController::showQuoteOfTheDay() {
    if (!config_.enabled) return;
    gesture_ = MascotGesture::Wave;
    gestureTicksRemaining_ = 16;
    say(quoteOfTheDay(), 48);
    ++quoteIndex_;
}

void MascotController::roar() {
    if (!config_.enabled) return;
    mood_ = MascotMood::Happy;
    gesture_ = MascotGesture::Roar;
    gestureTicksRemaining_ = 16;
    hop(1.0);
    say("ROOOAAR!", 24);
}

void MascotController::wave() {
    if (!config_.enabled) return;
    mood_ = MascotMood::Happy;
    gesture_ = MascotGesture::Wave;
    gestureTicksRemaining_ = 18;
    say("Hey there! ~tiny wave~", 26);
}

void MascotController::tick(int terminalWidth) {
    if (!isVisible()) return;

    ++animFrame_;

    // Natural eye-blink cycle.
    if (blinkTicksRemaining_ > 0) {
        --blinkTicksRemaining_;
    } else if (--nextBlinkIn_ <= 0) {
        blinkTicksRemaining_ = 2;
        nextBlinkIn_ = 18 + (animFrame_ % 19);
    }

    if (gestureTicksRemaining_ > 0) {
        --gestureTicksRemaining_;
        if (gestureTicksRemaining_ == 0) {
            gesture_ = MascotGesture::None;
        }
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

    // Vertical hop + gravity physics (including playful double-hops).
    if (y_ > 0.0 || vy_ != 0.0) {
        y_ += vy_;
        vy_ -= 0.28;
        if (y_ <= 0.0) {
            y_ = 0.0;
            vy_ = 0.0;
            if (pendingHops_ > 0) {
                --pendingHops_;
                vy_ = 0.72;
            }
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

    // Periodically share a Quote of the Day or dino tip when quiet.
    if (speech_.empty() && --nextQuoteIn_ <= 0) {
        showQuoteOfTheDay();
        nextQuoteIn_ = 180;
    }

    const int spriteWidth = currentSprite().width;
    const int maxPos = std::max(0, terminalWidth - spriteWidth - 2);

    if (pauseTicksRemaining_ > 0) {
        --pauseTicksRemaining_;
        vx_ += (0.0 - vx_) * 0.35;
        x_ = std::clamp(x_ + vx_, 0.0, static_cast<double>(maxPos));
        if (--nextGestureIn_ <= 0 && gesture_ == MascotGesture::None) {
            triggerRandomGesture();
        }
        if (pauseTicksRemaining_ == 0) {
            mood_ = MascotMood::Roaming;
            pickNextWanderTarget(maxPos);
        }
        return;
    }

    if (maxPos <= 0) {
        x_ = 0.0;
        vx_ = 0.0;
        return;
    }

    // Wander smoothly toward targetX_ (free movement, not just edge-to-edge).
    const double delta = targetX_ - x_;
    if (std::abs(delta) < 1.2) {
        std::uniform_int_distribution<int> pauseDist(10, 26);
        pauseTicksRemaining_ = pauseDist(rng_);
        mood_ = MascotMood::Idle;
        if (--nextGestureIn_ <= 0 && gesture_ == MascotGesture::None) {
            triggerRandomGesture();
        }
        return;
    }

    mood_ = MascotMood::Roaming;
    direction_ = (delta >= 0.0) ? 1 : -1;
    const double desiredVx = cruiseSpeed_ * static_cast<double>(direction_);
    vx_ += (desiredVx - vx_) * 0.22;
    x_ = std::clamp(x_ + vx_, 0.0, static_cast<double>(maxPos));
    stepPhase_ += std::abs(vx_) * 1.45;

    // Occasional playful mid-stride hop or gesture.
    if (--nextGestureIn_ <= 0 && gesture_ == MascotGesture::None) {
        triggerRandomGesture();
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
    gesture_ = MascotGesture::TailWag;
    gestureTicksRemaining_ = 20;
    pendingHops_ = 1;
    hop(0.95);
    say("*happy T-Rex stomp!*", 26);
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
            gesture_ = MascotGesture::Wave;
            gestureTicksRemaining_ = 14;
            hop(0.8);
            say("Saved!", 22);
            break;
        case core::CommandAction::GotoLine:
            hop(0.45);
            say(detail.empty() ? "Jumped!" : ("Line " + std::string(detail)), 16);
            break;
        case core::CommandAction::SearchNotes:
            gesture_ = MascotGesture::Sniff;
            gestureTicksRemaining_ = 14;
            say("Sniffing notes...", 18);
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
    const bool wag = (gesture_ == MascotGesture::TailWag) && pulse;
    const bool roaring = (gesture_ == MascotGesture::Roar) || (mood_ == MascotMood::Speaking && pulse);
    const bool waving = (gesture_ == MascotGesture::Wave);

    if (config_.style == "compact") {
        if (mood_ == MascotMood::Thinking) return {"", "", pulse ? "🦖?" : "🦖✦", "", "", "░▒░", 4, lifted};
        if (mood_ == MascotMood::Speaking) return {"", "", pulse ? "🦖)" : "🦖»", "", "", "░▒░", 4, lifted};
        if (mood_ == MascotMood::Happy) return {"", "", "🦖!", "", "", "░▒░", 4, lifted};
        if (mood_ == MascotMood::Sleeping) return {"", "", "🦖z", "", "", "░▒░", 4, lifted};
        return {"", "", stepA ? "🦖>" : "🦖 ", "", "", "░▒░", 4, lifted};
    }

    // 3D-shaded bipedal T-Rex silhouette (13 columns wide).
    std::string eye = blink ? "━" : "◉";
    if (mood_ == MascotMood::Happy || waving) eye = "^";
    else if (mood_ == MascotMood::Sleeping) eye = "─";
    else if (mood_ == MascotMood::Thinking) eye = "◎";
    else if (roaring) eye = "◈";

    const std::string shadow = lifted ? "   ░▒▒▒▒░    " : " ░▒▓▓▓▓▓▓▒░  ";

    const bool right = (direction_ >= 0);
    if (right) {
        std::string crown = "      ▄████▄ ";
        if (mood_ == MascotMood::Thinking) crown = pulse ? "  ✦   ▄████▄ " : "  ✧   ▄████▄ ";
        else if (mood_ == MascotMood::Sleeping) crown = pulse ? "  z   ▄████▄ " : "  Z   ▄████▄ ";
        else if (roaring) crown = "      ▄████▄✦";

        const std::string head = roaring
                                     ? ("     ▐█" + eye + "█▀▄  ")
                                     : (mood_ == MascotMood::Speaking
                                            ? ("     ▐█" + eye + "█▀▀» ")
                                            : ("     ▐█" + eye + "█▀▀▀ "));

        const std::string tail = wag ? "▀" : "▄";
        const std::string torso = waving
                                      ? (tail + "    ▐████▀  ")
                                      : (tail + "    ▐████▄  ");
        const std::string belly = wag ? "▄████████▀   " : "▀████████▀   ";

        std::string legs = "  ▐█   █▌    ";
        if (mood_ == MascotMood::Sleeping) {
            legs = "  ▄▄   ▄▄    ";
        } else if (std::abs(vx_) >= 0.10) {
            legs = stepA ? "  ▐█▀  ▀█▌   " : "   ▐█  █▌    ";
        } else if (gesture_ == MascotGesture::Sniff) {
            legs = "  ▐█   ▐█▄   ";
        }

        return {crown, head, torso, belly, legs, shadow, 13, lifted};
    }

    // Left-facing T-Rex silhouette (mirrored).
    std::string crown = " ▄████▄      ";
    if (mood_ == MascotMood::Thinking) crown = pulse ? " ▄████▄   ✦  " : " ▄████▄   ✧  ";
    else if (mood_ == MascotMood::Sleeping) crown = pulse ? " ▄████▄   z  " : " ▄████▄   Z  ";
    else if (roaring) crown = "✦▄████▄      ";

    const std::string head = roaring
                                 ? ("  ▄▀█" + eye + "█▌     ")
                                 : (mood_ == MascotMood::Speaking
                                        ? (" «▀▀█" + eye + "█▌     ")
                                        : (" ▀▀▀█" + eye + "█▌     "));

    const std::string tail = wag ? "▀" : "▄";
    const std::string torso = waving
                                  ? ("  ▀████▌    " + tail)
                                  : ("  ▄████▌    " + tail);
    const std::string belly = wag ? "   ▀████████▄" : "   ▀████████▀";

    std::string legs = "    ▐█   █▌  ";
    if (mood_ == MascotMood::Sleeping) {
        legs = "    ▄▄   ▄▄  ";
    } else if (std::abs(vx_) >= 0.10) {
        legs = stepA ? "   ▐█▀  ▀█▌  " : "    ▐█  █▌   ";
    } else if (gesture_ == MascotGesture::Sniff) {
        legs = "   ▄█▌   █▌  ";
    }

    return {crown, head, torso, belly, legs, shadow, 13, lifted};
}

ftxui::Element MascotController::render(int terminalWidth) const {
    using namespace ftxui;

    if (!isVisible()) {
        return text("");
    }

    const int width = std::max(32, terminalWidth);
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

    const int bubbleWidth = ftxui::string_width(speechBubble);
    const int spaceRight = std::max(0, width - (pos + sprite.width) - 2);
    const int spaceLeft = std::max(0, pos - 2);
    const bool bubbleFitsRight = !speechBubble.empty() && spaceRight >= bubbleWidth;
    const bool bubbleFitsLeft = !speechBubble.empty() && !bubbleFitsRight && spaceLeft >= bubbleWidth;
    const bool bubbleAbove = !speechBubble.empty() && !bubbleFitsRight && !bubbleFitsLeft;
    const bool placeLeft = bubbleFitsLeft;

    const Color crownColor = Color::RGB(167, 243, 208);  // Bright mint 3D top highlight
    const Color headColor = Color::RGB(52, 211, 153);    // Luminous emerald
    const Color torsoColor = Color::RGB(16, 185, 129);   // Rich dino emerald
    const Color bellyColor = Color::RGB(20, 184, 166);   // Teal underbelly
    const Color legColor = Color::RGB(13, 148, 136);     // Deep teal shade
    const Color shadowColor = Color::RGB(71, 85, 105);   // Slate shadow
    const Color bubbleColor = (mood_ == MascotMood::Thinking)
                                  ? Color::RGB(192, 132, 252)
                                  : (gesture_ == MascotGesture::Roar
                                         ? Color::RGB(251, 191, 36)
                                         : Color::RGB(56, 189, 248));

    if (sprite.crownLine.empty()) {
        Elements row;
        if (pos > 0) row.push_back(text(std::string(static_cast<std::size_t>(pos), ' ')));
        row.push_back(text(sprite.torsoLine) | bold | color(headColor));
        if (!speechBubble.empty()) {
            row.push_back(text(speechBubble) | color(bubbleColor));
        }
        return hbox(std::move(row));
    }

    auto makeRow = [&](const std::string& line, Color fg, bool isBold, bool attachBubble) -> Element {
        Elements parts;
        if (attachBubble && !speechBubble.empty() && !bubbleAbove) {
            if (placeLeft) {
                const int leftPad = std::max(0, pos - bubbleWidth - 1);
                if (leftPad > 0) parts.push_back(text(std::string(static_cast<std::size_t>(leftPad), ' ')));
                parts.push_back(text(speechBubble) | color(bubbleColor) | bold);
                parts.push_back(text(" "));
                Element sp = text(line) | color(fg);
                if (isBold) sp = sp | bold;
                parts.push_back(std::move(sp));
            } else {
                if (pos > 0) parts.push_back(text(std::string(static_cast<std::size_t>(pos), ' ')));
                Element sp = text(line) | color(fg);
                if (isBold) sp = sp | bold;
                parts.push_back(std::move(sp));
                parts.push_back(text(" "));
                parts.push_back(text(speechBubble) | color(bubbleColor) | bold);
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
    if (bubbleAbove) {
        rows.push_back(hbox({
            text(speechBubble) | color(bubbleColor) | bold,
        }) | center);
    } else if (!sprite.lifted) {
        rows.push_back(text(""));
    }
    rows.push_back(makeRow(sprite.crownLine, crownColor, true, false));
    rows.push_back(makeRow(sprite.headLine, headColor, true, true));
    rows.push_back(makeRow(sprite.torsoLine, torsoColor, true, false));
    rows.push_back(makeRow(sprite.bellyLine, bellyColor, false, false));
    rows.push_back(makeRow(sprite.legsLine, legColor, false, false));
    if (sprite.lifted) {
        rows.push_back(text(""));
    }
    rows.push_back(makeRow(sprite.shadowLine, shadowColor, false, false));

    return vbox(std::move(rows));
}

}  // namespace termi_rex::component
