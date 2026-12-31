#include "core/command_parser.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>

namespace termi_rex::core {

namespace {

std::string trim(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return std::string(sv);
}

std::optional<int> parsePositiveInt(std::string_view sv) {
    if (sv.empty()) return std::nullopt;
    int value = 0;
    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value);
    if (ec != std::errc() || ptr != sv.data() + sv.size() || value <= 0) {
        return std::nullopt;
    }
    return value;
}

std::string splitFirstWord(std::string_view input, std::string& rest) {
    const auto trimmed = trim(input);
    std::size_t idx = 0;
    while (idx < trimmed.size() && !std::isspace(static_cast<unsigned char>(trimmed[idx]))) {
        ++idx;
    }
    std::string head = trimmed.substr(0, idx);
    rest = idx < trimmed.size() ? trim(std::string_view(trimmed).substr(idx)) : std::string{};
    return head;
}

}  // namespace

CommandParser::CommandParser(std::map<std::string, std::string> aliases)
    : aliases_(std::move(aliases)) {}

void CommandParser::setAliases(std::map<std::string, std::string> aliases) {
    aliases_ = std::move(aliases);
}

std::vector<std::string> CommandParser::tokenize(std::string_view input) {
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i < input.size()) {
        while (i < input.size() && std::isspace(static_cast<unsigned char>(input[i]))) {
            ++i;
        }
        if (i >= input.size()) break;

        std::string token;
        if (input[i] == '"' || input[i] == '\'') {
            const char quote = input[i++];
            while (i < input.size() && input[i] != quote) {
                if (input[i] == '\\' && i + 1 < input.size() && input[i + 1] == quote) {
                    ++i;
                }
                token.push_back(input[i++]);
            }
            if (i < input.size() && input[i] == quote) {
                ++i;
            }
        } else {
            while (i < input.size() && !std::isspace(static_cast<unsigned char>(input[i]))) {
                token.push_back(input[i++]);
            }
        }
        out.push_back(std::move(token));
    }
    return out;
}

ParsedCommand CommandParser::parse(std::string_view rawCommand) const {
    std::string trimmed = trim(rawCommand);
    if (!trimmed.empty() && trimmed.front() == ':') {
        trimmed = trim(std::string_view(trimmed).substr(1));
    }

    ParsedCommand result;
    if (trimmed.empty()) {
        result.action = CommandAction::Empty;
        return result;
    }

    if (const auto line = parsePositiveInt(trimmed); line.has_value()) {
        result.action = CommandAction::GotoLine;
        result.name = trimmed;
        result.lineNumber = line;
        return result;
    }

    std::string rest;
    std::string cmd = splitFirstWord(trimmed, rest);

    // Apply single-hop alias expansion (aliases may map to e.g. "ai" or "rex pet").
    if (const auto it = aliases_.find(cmd); it != aliases_.end()) {
        const std::string expanded = rest.empty() ? it->second : (it->second + " " + rest);
        cmd = splitFirstWord(expanded, rest);
    }

    result.name = cmd;
    result.argument = rest;
    result.tokens = tokenize(rest);

    if (cmd == "w" || cmd == "write") {
        result.action = CommandAction::Write;
    } else if (cmd == "q" || cmd == "quit") {
        result.action = CommandAction::Quit;
    } else if (cmd == "q!") {
        result.action = CommandAction::ForceQuit;
    } else if (cmd == "wq" || cmd == "x") {
        result.action = CommandAction::WriteQuit;
    } else if (cmd == "new") {
        result.action = CommandAction::NewNote;
    } else if (cmd == "open" || cmd == "e") {
        result.action = CommandAction::OpenNote;
    } else if (cmd == "notes") {
        result.action = CommandAction::ListNotes;
    } else if (cmd == "delete") {
        result.action = CommandAction::DeleteNote;
    } else if (cmd == "search") {
        result.action = CommandAction::SearchNotes;
    } else if (cmd == "import") {
        result.action = CommandAction::ImportFile;
    } else if (cmd == "export") {
        result.action = CommandAction::ExportFile;
    } else if (cmd == "ai") {
        result.action = CommandAction::AskAi;
    } else if (cmd == "voice" || cmd == "say" || cmd == "listen") {
        result.action = CommandAction::Voice;
    } else if (cmd == "sidebar" || cmd == "files" || cmd == "explorer") {
        result.action = CommandAction::Sidebar;
    } else if (cmd == "bn" || cmd == "bnext" || cmd == "tabnext" || cmd == "tabn") {
        result.action = CommandAction::BufferNext;
    } else if (cmd == "bp" || cmd == "bprev" || cmd == "tabprev" || cmd == "tabp") {
        result.action = CommandAction::BufferPrev;
    } else if (cmd == "bd" || cmd == "bd!" || cmd == "bdelete" || cmd == "tabc") {
        result.action = CommandAction::BufferClose;
    } else if (cmd == "buffers" || cmd == "tabs" || cmd == "ls") {
        result.action = CommandAction::BufferList;
    } else if (cmd == "setup" || cmd == "config") {
        result.action = CommandAction::Setup;
    } else if (cmd == "rex" || cmd == "mascot") {
        result.action = CommandAction::Mascot;
    } else if (cmd == "help" || cmd == "h") {
        result.action = CommandAction::Help;
    } else {
        result.action = CommandAction::Unknown;
    }

    return result;
}

}  // namespace termi_rex::core
