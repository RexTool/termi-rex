#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace termi_rex::core {

enum class CommandAction {
    Empty,
    Write,
    Quit,
    ForceQuit,
    WriteQuit,
    GotoLine,
    NewNote,
    OpenNote,
    ListNotes,
    DeleteNote,
    SearchNotes,
    ImportFile,
    ExportFile,
    AskAi,
    Voice,
    Sidebar,
    BufferNext,
    BufferPrev,
    BufferClose,
    BufferList,
    Setup,
    Mascot,
    Help,
    Unknown,
};

struct ParsedCommand {
    CommandAction action = CommandAction::Unknown;
    std::string name;
    std::string argument;
    std::vector<std::string> tokens;
    std::optional<int> lineNumber;
};

class CommandParser {
public:
    explicit CommandParser(std::map<std::string, std::string> aliases = {});

    void setAliases(std::map<std::string, std::string> aliases);
    [[nodiscard]] ParsedCommand parse(std::string_view rawCommand) const;

    static std::vector<std::string> tokenize(std::string_view input);

private:
    std::map<std::string, std::string> aliases_;
};

}  // namespace termi_rex::core
