#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <string>
#include <unordered_set>
#include <unordered_map>
#include <utility>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <conio.h>
#include <io.h>
#else
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace {
struct Key {
    enum Code { Character, Enter, Backspace, Delete, Left, Right, Up, Down, Home, End, PageUp, PageDown, Quit, Save, Find, NextMatch, PreviousMatch, Unknown } code = Unknown;
    char ch = 0;
};

class Terminal {
public:
    Terminal() {
#ifdef _WIN32
        output_ = GetStdHandle(STD_OUTPUT_HANDLE);
        // Native Windows consoles expose a console handle. MSYS2 terminals
        // such as mintty/CLANG64 often expose a tty without one, so detect
        // both. The alternate-screen escape sequences work in either tty.
        screenActive_ = _isatty(_fileno(stdout)) != 0;
        if (GetConsoleMode(output_, &originalOutputMode_)) {
            haveOutputMode_ = true;
            if (SetConsoleMode(output_, originalOutputMode_ |
                    ENABLE_VIRTUAL_TERMINAL_PROCESSING | ENABLE_PROCESSED_OUTPUT))
                screenActive_ = true;
        }
#else
        screenActive_ = isatty(STDOUT_FILENO) != 0;
        if (isatty(STDIN_FILENO)) {
            tcgetattr(STDIN_FILENO, &original_);
            termios raw = original_;
            raw.c_lflag &= static_cast<tcflag_t>(~(ECHO | ICANON | IEXTEN | ISIG));
            raw.c_iflag &= static_cast<tcflag_t>(~(IXON | ICRNL | BRKINT | INPCK | ISTRIP));
            raw.c_oflag &= static_cast<tcflag_t>(~OPOST);
            raw.c_cflag |= CS8;
            raw.c_cc[VMIN] = 1;
            raw.c_cc[VTIME] = 0;
            tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
            active_ = true;
        }
#endif
        const char* noColor = std::getenv("NO_COLOR");
        const char* term = std::getenv("TERM");
        color_ = noColor == nullptr && !(term && std::string(term) == "dumb");
        if (screenActive_)
            std::cout << "\x1b[?1049h\x1b[?25l\x1b[2J" << std::flush;
    }

    ~Terminal() {
        restoreScreen();
#ifndef _WIN32
        if (active_) tcsetattr(STDIN_FILENO, TCSAFLUSH, &original_);
#else
        if (haveOutputMode_) SetConsoleMode(output_, originalOutputMode_);
#endif
    }

    // Leave the terminal exactly as the user found it, like nano.
    // The destructor calls this too, so restoration is a safe fallback.
    void restoreScreen() {
        if (!screenActive_) return;
        std::cout << "\x1b[0m\x1b[?25h\x1b[?1049l" << std::flush;
        screenActive_ = false;
    }

    void move(int row, int col) { std::cout << "\x1b[" << row << ';' << col << 'H'; }
    void reset() { if (color_) std::cout << "\x1b[0m"; }
    void dim() { if (color_) std::cout << "\x1b[2m"; }
    void style(const std::string& value) {
        if (!color_) return;
        static const std::unordered_map<std::string, std::string> codes = {
            {"black","30"},{"red","31"},{"green","32"},{"yellow","33"},
            {"blue","34"},{"magenta","35"},{"cyan","36"},{"white","37"},
            {"bright_black","90"},{"bright_red","91"},{"bright_green","92"},
            {"bright_yellow","93"},{"bright_blue","94"},{"bright_magenta","95"},
            {"bright_cyan","96"},{"bright_white","97"},{"dim","2"},{"reverse","7"},
            {"default","0"},{"none","0"}
        };
        // Accept #RRGGBB foreground colors and bg:#RRGGBB backgrounds.
        std::string normalized = value;
        std::transform(normalized.begin(), normalized.end(), normalized.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const bool background = normalized.rfind("bg:", 0) == 0;
        const std::string hex = background ? normalized.substr(3) : normalized;
        if (hex.size() == 7 && hex[0] == '#') {
            auto digit = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            int rgb[3] = {};
            for (int i = 0; i < 3; ++i) {
                const int high = digit(hex[1 + i * 2]);
                const int low = digit(hex[2 + i * 2]);
                if (high < 0 || low < 0) return;
                rgb[i] = high * 16 + low;
            }
            std::cout << "\x1b[" << (background ? "48" : "38") << ";2;"
                      << rgb[0] << ';' << rgb[1] << ';' << rgb[2] << 'm';
            return;
        }
        auto it = codes.find(value);
        if (it != codes.end()) std::cout << "\x1b[" << it->second << "m";
    }
    void cyan() { style("cyan"); }
    void green() { style("green"); }
    void yellow() { style("yellow"); }
    void magenta() { style("magenta"); }
    void reverse() { if (color_) std::cout << "\x1b[7m"; }
    void hideCursor() { std::cout << "\x1b[?25l"; }
    void showCursor() { std::cout << "\x1b[?25h" << std::flush; }

    std::pair<int, int> size() const {
#ifdef _WIN32
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (GetConsoleScreenBufferInfo(output_, &info))
            return {info.srWindow.Bottom - info.srWindow.Top + 1, info.srWindow.Right - info.srWindow.Left + 1};
#else
        winsize ws{};
        if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row && ws.ws_col)
            return {ws.ws_row, ws.ws_col};
#endif
        return {24, 80};
    }

    Key readKey() {
#ifdef _WIN32
        int c = _getch();
        if (c == 0 || c == 224) {
            switch (_getch()) {
                case 72: return {Key::Up}; case 80: return {Key::Down};
                case 75: return {Key::Left}; case 77: return {Key::Right};
                case 71: return {Key::Home}; case 79: return {Key::End};
                case 73: return {Key::PageUp}; case 81: return {Key::PageDown};
                case 83: return {Key::Delete}; default: return {};
            }
        }
#else
        unsigned char c = 0;
        if (read(STDIN_FILENO, &c, 1) != 1) return {};
        if (c == 27) {
            unsigned char a = 0, b = 0;
            if (read(STDIN_FILENO, &a, 1) != 1 || a != '[' || read(STDIN_FILENO, &b, 1) != 1) return {};
            if (b >= '0' && b <= '9') {
                unsigned char tail = 0;
                if (read(STDIN_FILENO, &tail, 1) != 1 || tail != '~') return {};
                if (b == '3') return {Key::Delete};
                if (b == '5') return {Key::PageUp};
                if (b == '6') return {Key::PageDown};
                return {};
            }
            switch (b) {
                case 'A': return {Key::Up}; case 'B': return {Key::Down};
                case 'C': return {Key::Right}; case 'D': return {Key::Left};
                case 'H': return {Key::Home}; case 'F': return {Key::End};
                default: return {};
            }
        }
#endif
        if (c == 9) return {Key::Character, '\t'};
        if (c == 24 || c == 17) return {Key::Quit};
        if (c == 19) return {Key::Save};
        if (c == 6) return {Key::Find};
        if (c == 14) return {Key::NextMatch};
        if (c == 16) return {Key::PreviousMatch};
        if (c == 13 || c == 10) return {Key::Enter};
        if (c == 8 || c == 127) return {Key::Backspace};
        if (c >= 32 && c <= 126) return {Key::Character, static_cast<char>(c)};
        return {};
    }

private:
    bool color_ = true;
    bool screenActive_ = false;
#ifdef _WIN32
    HANDLE output_ = INVALID_HANDLE_VALUE;
    DWORD originalOutputMode_ = 0;
    bool haveOutputMode_ = false;
#else
    termios original_{};
    bool active_ = false;
#endif
};

class Editor {
public:
    explicit Editor(std::string filename) : filename_(std::move(filename)) {
        if (filename_.empty()) filename_ = "[No Name]";
        else load();
        if (lines_.empty()) lines_.emplace_back();
        loadConfig();
        loadSyntaxDefinitions();
    }
    void run() {
        while (!quit_) {
            render();
            process(terminal_.readKey());
        }
        terminal_.restoreScreen();
    }

private:
    Terminal terminal_;
    std::string filename_;
    std::vector<std::string> lines_;
    int row_ = 0, col_ = 0, rowOffset_ = 0, colOffset_ = 0;
    bool dirty_ = false, quit_ = false;
    struct SyntaxDefinition {
        std::unordered_set<std::string> keywords;
        std::string lineComment;
        std::string extensions;
        std::string quotes = "\"'";
        std::vector<std::string> variableDeclarations;
        std::vector<std::string> specialTokens;
        std::vector<std::string> suffixTokens;
        std::vector<std::string> bracketTokens;
        std::vector<std::string> mathTokens;
        struct ConditionalRule {
            std::string entry;
            std::string section;
        };
        struct ConditionalColorRule {
            std::string entry;
            std::string token;
            std::string color;
        };
        std::vector<ConditionalRule> conditionalRules;
        std::vector<ConditionalColorRule> conditionalColorRules;
        std::unordered_map<std::string, std::vector<std::string>> conditionalSections;
    };
    std::unordered_map<std::string, std::string> colors_ = {
        {"keyword","#56B6C2"},{"string","#98C379"},{"number","#E5C07B"},
        {"comment","#6B7280"},{"special","#C678DD"},{"variable","#E06C75"},
        {"suffix","#D19A66"},{"bracket","#ABB2BF"},{"math","#56B6C2"},
        {"conditional","#4EC9B0"},
        {"line_number","#7F848E"},{"status_bar","bg:#30343B"}
    };
    std::unordered_map<std::string, SyntaxDefinition> syntaxes_;
    std::filesystem::path syntaxDirectory_;
    std::string message_ = "Ctrl-S save | Ctrl-X exit | Arrows move";

    void load() {
        std::ifstream in(filename_, std::ios::binary);
        if (!in) { message_ = "New file: " + filename_; return; }
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines_.push_back(line);
        }
        message_ = "Opened " + filename_;
    }

    static std::string trim(std::string value) {
        const auto first = value.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return {};
        const auto last = value.find_last_not_of(" \t\r\n");
        return value.substr(first, last - first + 1);
    }

    void loadConfig() {
        std::string homePath;
#ifdef _WIN32
        // MSYS2's HOME is POSIX-style; translate it before using std::filesystem
        // from this native MinGW executable.
        if (const char* home = std::getenv("HOME"); home && *home) {
            const std::string msysHome(home);
            if (msysHome.find('"') == std::string::npos &&
                msysHome.find('\n') == std::string::npos) {
                const std::string command = "cygpath -w \"" + msysHome + "\" 2>NUL";
                FILE* pipe = _popen(command.c_str(), "r");
                if (pipe) {
                    char buffer[4096];
                    if (std::fgets(buffer, sizeof(buffer), pipe))
                        homePath = trim(buffer);
                    _pclose(pipe);
                }
            }
        }
        if (homePath.empty()) {
            if (const char* profile = std::getenv("USERPROFILE"); profile && *profile)
                homePath = profile;
        }
#else
        if (const char* home = std::getenv("HOME"); home && *home)
            homePath = home;
#endif
        if (homePath.empty()) return;
        const std::filesystem::path homeDirectory(homePath);
        const std::filesystem::path config = homeDirectory / ".yseditrc";
        std::ifstream in(config);
        if (!in) {
            syntaxDirectory_ = homeDirectory / ".ysedit" / "syntax";
            return;
        }
        std::string section, line;
        while (std::getline(in, line)) {
            line = trim(line);
            if (line.empty() || line[0] == '#' || line[0] == ';') continue;
            if (line.front() == '[' && line.back() == ']') {
                section = line.substr(1, line.size() - 2);
                continue;
            }
            const auto equals = line.find('=');
            if (equals == std::string::npos) continue;
            const std::string key = trim(line.substr(0, equals));
            const std::string value = trim(line.substr(equals + 1));
            if (section == "color") colors_[key] = value;
            else if (key == "syntax_dir") {
                std::string expanded = value;
                if (expanded.rfind("~/", 0) == 0) expanded = homeDirectory.string() + expanded.substr(1);
                syntaxDirectory_ = expanded;
            }
        }
        if (syntaxDirectory_.empty())
            syntaxDirectory_ = homeDirectory / ".ysedit" / "syntax";
    }

    void loadSyntaxDefinitions() {
        SyntaxDefinition shay;
        shay.extensions = ".shay,.shaii,.shaz";
        shay.lineComment = "#%";
        shay.keywords = {"$declr","$shaiiport","$shazport","brew","ifit","elseit","exec",
            "finish","forw","instxt","instxtexit","insval","inpvarforw","andit","orit",
            "notit","true","false","!#","$regint","$regdec","forlp","clsfor","ostat","osec"};
        syntaxes_["shay"] = std::move(shay);
        if (syntaxDirectory_.empty()) return;
        std::error_code ec;
        if (!std::filesystem::is_directory(syntaxDirectory_, ec)) return;
        for (const auto& entry : std::filesystem::directory_iterator(syntaxDirectory_, ec)) {
            if (ec || !entry.is_regular_file() || entry.path().extension() != ".txt") continue;
            std::ifstream in(entry.path());
            if (!in) continue;
            SyntaxDefinition definition;
            std::string section, line;
            auto appendList = [](std::vector<std::string>& destination, const std::string& value) {
                std::size_t start = 0;
                while (start <= value.size()) {
                    const auto comma = value.find(',', start);
                    const std::string token = trim(value.substr(start,
                        comma == std::string::npos ? std::string::npos : comma - start));
                    if (!token.empty()) destination.push_back(token);
                    if (comma == std::string::npos) break;
                    start = comma + 1;
                }
            };
            while (std::getline(in, line)) {
                line = trim(line);
                if (line.empty() || line[0] == '#' || line[0] == ';') continue;
                if (line.front() == '[' && line.back() == ']') {
                    section = trim(line.substr(1, line.size() - 2));
                    continue;
                }
                if (section == "if") {
                    const std::string prefix = "if !#entryuse follw <";
                    if (line.rfind(prefix, 0) == 0) {
                        const auto entryEnd = line.find('>', prefix.size());
                        if (entryEnd != std::string::npos) {
                            const auto useStart = line.find("use [", entryEnd + 1);
                            if (useStart != std::string::npos) {
                                const auto sectionEnd = line.find(']', useStart + 5);
                                if (sectionEnd != std::string::npos) {
                                    SyntaxDefinition::ConditionalRule rule;
                                    rule.entry = trim(line.substr(prefix.size(),
                                        entryEnd - prefix.size()));
                                    rule.section = trim(line.substr(useStart + 5,
                                        sectionEnd - (useStart + 5)));
                                    if (!rule.entry.empty() && !rule.section.empty())
                                        definition.conditionalRules.push_back(std::move(rule));
                                }
                            }
                        }
                    } else {
                        // Example: if <inout> presnt colr 'inout' #1325ab
                        const std::string conditionPrefix = "if <";
                        if (line.rfind(conditionPrefix, 0) == 0) {
                            const auto entryEnd = line.find('>', conditionPrefix.size());
                            const auto colorKeyword = line.find("presnt colr", entryEnd == std::string::npos
                                ? conditionPrefix.size() : entryEnd + 1);
                            if (entryEnd != std::string::npos && colorKeyword != std::string::npos) {
                                const auto quoteStart = line.find('\'', colorKeyword + 11);
                                const auto quoteEnd = quoteStart == std::string::npos
                                    ? std::string::npos : line.find('\'', quoteStart + 1);
                                if (quoteStart != std::string::npos && quoteEnd != std::string::npos) {
                                    const auto colorStart = line.find_first_not_of(" \\t", quoteEnd + 1);
                                    if (colorStart != std::string::npos) {
                                        SyntaxDefinition::ConditionalColorRule rule;
                                        rule.entry = trim(line.substr(conditionPrefix.size(),
                                            entryEnd - conditionPrefix.size()));
                                        rule.token = line.substr(quoteStart + 1,
                                            quoteEnd - quoteStart - 1);
                                        rule.color = trim(line.substr(colorStart));
                                        if (!rule.entry.empty() && !rule.token.empty() &&
                                            !rule.color.empty())
                                            definition.conditionalColorRules.push_back(std::move(rule));
                                    }
                                }
                            }
                        }
                    }
                    continue;
                }
                const auto equals = line.find('=');
                if (equals != std::string::npos) {
                    const std::string key = trim(line.substr(0, equals));
                    const std::string value = trim(line.substr(equals + 1));
                    if (section == "syntax" && key == "extensions") definition.extensions = value;
                    else if (section == "comments" && key == "line") definition.lineComment = value;
                    else if (section == "strings" && key == "quotes") definition.quotes = value;
                    else if (section == "variables" && key == "declarations")
                        appendList(definition.variableDeclarations, value);
                    continue;
                }
                if (section == "keywords") definition.keywords.insert(line);
                else if (section == "comments" && definition.lineComment.empty()) definition.lineComment = line;
                else if (section == "strings" && line.size() == 1) definition.quotes += line;
                else if (section == "special") definition.specialTokens.push_back(line);
                else if (section == "suffix") definition.suffixTokens.push_back(line);
                else if (section == "brackets") definition.bracketTokens.push_back(line);
                else if (section == "math") definition.mathTokens.push_back(line);
                else if (!section.empty() && section != "syntax" &&
                         section != "comments" && section != "strings" &&
                         section != "variables")
                    definition.conditionalSections[section].push_back(line);
            }
            auto longestFirst = [](std::vector<std::string>& tokens) {
                std::sort(tokens.begin(), tokens.end(), [](const std::string& a, const std::string& b) {
                    return a.size() > b.size();
                });
                tokens.erase(std::unique(tokens.begin(), tokens.end()), tokens.end());
            };
            longestFirst(definition.specialTokens);
            longestFirst(definition.suffixTokens);
            longestFirst(definition.bracketTokens);
            longestFirst(definition.mathTokens);
            for (auto& sectionTokens : definition.conditionalSections)
                longestFirst(sectionTokens.second);
            if (!definition.extensions.empty())
                syntaxes_[entry.path().stem().string()] = std::move(definition);
        }
    }

    const SyntaxDefinition* syntaxForFile() const {
        const std::string extension = std::filesystem::path(filename_).extension().string();
        for (const auto& item : syntaxes_) {
            std::string list = item.second.extensions;
            std::size_t start = 0;
            while (start <= list.size()) {
                const auto comma = list.find(',', start);
                const std::string candidate = trim(list.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
                if (candidate == extension) return &item.second;
                if (comma == std::string::npos) break;
                start = comma + 1;
            }
        }
        return nullptr;
    }

    void applyColor(const std::string& key) {
        auto it = colors_.find(key);
        if (it != colors_.end()) terminal_.style(it->second);
    }

    bool save() {
        if (filename_ == "[No Name]") {
            message_ = "Start YSEdit with a filename to save";
            return false;
        }
        std::ofstream out(filename_, std::ios::binary | std::ios::trunc);
        if (!out) { message_ = "Could not write " + filename_; return false; }
        for (std::size_t i = 0; i < lines_.size(); ++i) {
            out << lines_[i];
            if (i + 1 < lines_.size()) out << '\n';
        }
        if (!out) { message_ = "Write failed"; return false; }
        dirty_ = false;
        message_ = "Saved " + filename_;
        return true;
    }

    void requestQuit() {
        if (!dirty_) {
            quit_ = true;
            return;
        }
        message_ = "Unsaved changes: Y=save and quit | N=discard and quit | any other key=cancel";
        render();
        const Key answer = terminal_.readKey();
        if (answer.code == Key::Character && (answer.ch == 'y' || answer.ch == 'Y')) {
            if (save()) quit_ = true;
        } else if (answer.code == Key::Character && (answer.ch == 'n' || answer.ch == 'N')) {
            quit_ = true;
        } else {
            message_ = "Quit cancelled";
        }
    }

    int visibleRows() const { return std::max(1, terminal_.size().first - 2); }

    static int visualColumn(const std::string& line, int byteColumn) {
        int visual = 0;
        const int limit = std::min(byteColumn, static_cast<int>(line.size()));
        for (int i = 0; i < limit; ++i) {
            if (line[i] == '\t') visual += 8 - (visual % 8);
            else ++visual;
        }
        return visual;
    }

    static int byteColumnAtVisual(const std::string& line, int targetVisual) {
        int visual = 0;
        for (int i = 0; i < static_cast<int>(line.size()); ++i) {
            if (visual >= targetVisual) return i;
            const int next = visual + (line[i] == '\t' ? 8 - (visual % 8) : 1);
            if (targetVisual < next) return i;
            visual = next;
        }
        return static_cast<int>(line.size());
    }

    void process(Key key) {
        switch (key.code) {
            case Key::Quit:
                requestQuit();
                break;
            case Key::Save: save(); break;
            case Key::Find: {
                std::string query = prompt("Find: ");
                if (!query.empty()) findMatch(query, true);
                break;
            }
            case Key::NextMatch: findMatch(lastSearch_, true); break;
            case Key::PreviousMatch: findMatch(lastSearch_, false); break;
            case Key::Character:
                lines_[row_].insert(lines_[row_].begin() + col_, key.ch); ++col_; dirty_ = true; break;
            case Key::Enter: {
                std::string tail = lines_[row_].substr(col_);
                lines_[row_].erase(col_);
                lines_.insert(lines_.begin() + row_ + 1, tail);
                ++row_; col_ = 0; dirty_ = true; break;
            }
            case Key::Backspace:
                if (col_ > 0) { lines_[row_].erase(col_ - 1, 1); --col_; dirty_ = true; }
                else if (row_ > 0) {
                    col_ = static_cast<int>(lines_[row_ - 1].size());
                    lines_[row_ - 1] += lines_[row_];
                    lines_.erase(lines_.begin() + row_); --row_; dirty_ = true;
                }
                break;
            case Key::Delete:
                if (col_ < static_cast<int>(lines_[row_].size())) { lines_[row_].erase(col_, 1); dirty_ = true; }
                else if (row_ + 1 < static_cast<int>(lines_.size())) {
                    lines_[row_] += lines_[row_ + 1];
                    lines_.erase(lines_.begin() + row_ + 1); dirty_ = true;
                }
                break;
            case Key::Left:
                if (col_ > 0) --col_;
                else if (row_ > 0) { --row_; col_ = static_cast<int>(lines_[row_].size()); }
                break;
            case Key::Right:
                if (col_ < static_cast<int>(lines_[row_].size())) ++col_;
                else if (row_ + 1 < static_cast<int>(lines_.size())) { ++row_; col_ = 0; }
                break;
            case Key::Up:
                if (row_ > 0) {
                    const int target = visualColumn(lines_[row_], col_);
                    --row_;
                    col_ = byteColumnAtVisual(lines_[row_], target);
                }
                break;
            case Key::Down:
                if (row_ + 1 < static_cast<int>(lines_.size())) {
                    const int target = visualColumn(lines_[row_], col_);
                    ++row_;
                    col_ = byteColumnAtVisual(lines_[row_], target);
                }
                break;
            case Key::Home: col_ = 0; break;
            case Key::End: col_ = static_cast<int>(lines_[row_].size()); break;
            case Key::PageUp: row_ = std::max(0, row_ - visibleRows()); col_ = std::min(col_, static_cast<int>(lines_[row_].size())); break;
            case Key::PageDown: row_ = std::min(static_cast<int>(lines_.size()) - 1, row_ + visibleRows()); col_ = std::min(col_, static_cast<int>(lines_[row_].size())); break;
            default: break;
        }
    }

    std::string lastSearch_;

    std::string prompt(const std::string& label) {
        std::string value;
        message_ = label;
        while (true) {
            render();
            Key key = terminal_.readKey();
            if (key.code == Key::Enter) break;
            if (key.code == Key::Backspace) {
                if (!value.empty()) value.pop_back();
            } else if (key.code == Key::Character) {
                value.push_back(key.ch);
            } else if (key.code == Key::Quit) {
                message_ = "Search cancelled";
                return {};
            }
            message_ = label + value;
        }
        return value;
    }

    void findMatch(const std::string& query, bool forward) {
        if (query.empty()) {
            message_ = "No previous search";
            return;
        }
        lastSearch_ = query;
        const int count = static_cast<int>(lines_.size());
        for (int step = 0; step < count; ++step) {
            int targetRow = forward ? (row_ + step) % count : (row_ - step + count) % count;
            const std::string& line = lines_[targetRow];
            std::size_t found = std::string::npos;
            if (forward) {
                std::size_t start = step == 0 ? static_cast<std::size_t>(std::min(col_ + 1, static_cast<int>(line.size()))) : 0;
                found = line.find(query, start);
            } else {
                std::size_t start = step == 0 ? static_cast<std::size_t>(std::max(0, col_ - 1)) : line.size();
                found = line.rfind(query, start);
            }
            if (found != std::string::npos) {
                row_ = targetRow;
                col_ = static_cast<int>(found);
                message_ = "Found: " + query;
                return;
            }
        }
        message_ = "Not found: " + query;
    }

    static bool wordChar(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               c == '_' || c == '$' || c == '!';
    }

    bool isDeclaredVariable(const std::string& name, const SyntaxDefinition* syntax) const {
        if (!syntax || syntax->variableDeclarations.empty() || name.empty()) return false;
        auto identifierChar = [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                   (c >= '0' && c <= '9') || c == '_';
        };
        for (const auto& sourceLine : lines_) {
            for (const auto& declaration : syntax->variableDeclarations) {
                std::size_t position = 0;
                while ((position = sourceLine.find(declaration, position)) != std::string::npos) {
                    const bool leftBoundary = position == 0 ||
                        !wordChar(sourceLine[position - 1]);
                    const std::size_t afterDeclaration = position + declaration.size();
                    const bool rightBoundary = afterDeclaration == sourceLine.size() ||
                        !identifierChar(sourceLine[afterDeclaration]);
                    if (leftBoundary && rightBoundary) {
                        std::size_t variableStart = afterDeclaration;
                        while (variableStart < sourceLine.size() &&
                               (sourceLine[variableStart] == ' ' || sourceLine[variableStart] == '\t'))
                            ++variableStart;
                        std::size_t variableEnd = variableStart;
                        while (variableEnd < sourceLine.size() &&
                               identifierChar(sourceLine[variableEnd])) ++variableEnd;
                        if (variableEnd > variableStart &&
                            sourceLine.substr(variableStart, variableEnd - variableStart) == name)
                            return true;
                    }
                    position = afterDeclaration;
                }
            }
        }
        return false;
    }

    bool entryIsImported(const std::string& entryName) const {
        for (const auto& sourceLine : lines_) {
            const auto directive = sourceLine.find("!#entryuse");
            if (directive == std::string::npos) continue;
            const auto open = sourceLine.find('<', directive + 10);
            if (open == std::string::npos) continue;
            const auto close = sourceLine.find('>', open + 1);
            if (close == std::string::npos) continue;
            if (trim(sourceLine.substr(open + 1, close - open - 1)) == entryName)
                return true;
        }
        return false;
    }

    void drawSyntax(const std::string& line, int startColumn, int width) {
        const SyntaxDefinition* syntax = syntaxForFile();
        std::vector<std::string> activeConditionalTokens;
        std::vector<SyntaxDefinition::ConditionalColorRule> activeConditionalColors;
        if (syntax) {
            for (const auto& rule : syntax->conditionalRules) {
                if (!entryIsImported(rule.entry)) continue;
                const auto section = syntax->conditionalSections.find(rule.section);
                if (section != syntax->conditionalSections.end())
                    activeConditionalTokens.insert(activeConditionalTokens.end(),
                        section->second.begin(), section->second.end());
            }
            for (const auto& rule : syntax->conditionalColorRules) {
                if (entryIsImported(rule.entry))
                    activeConditionalColors.push_back(rule);
            }
        }
        std::sort(activeConditionalTokens.begin(), activeConditionalTokens.end(),
            [](const std::string& a, const std::string& b) {
                return a.size() > b.size();
            });
        activeConditionalTokens.erase(
            std::unique(activeConditionalTokens.begin(), activeConditionalTokens.end()),
            activeConditionalTokens.end());
        int visual = 0;
        const int endColumn = startColumn + width;
        auto emit = [&](char ch) {
            const int cells = ch == '\t' ? 8 - (visual % 8) : 1;
            for (int cell = 0; cell < cells; ++cell) {
                if (visual >= startColumn && visual < endColumn)
                    std::cout << (ch == '\t' ? ' ' : ch);
                ++visual;
            }
        };
        auto matches = [&](const std::vector<std::string>& tokens, int position,
                           std::string& matched) {
            if (!syntax) return false;
            for (const auto& token : tokens) {
                if (!token.empty() && line.compare(static_cast<std::size_t>(position),
                        token.size(), token) == 0) {
                    matched = token;
                    return true;
                }
            }
            return false;
        };
        for (int i = 0; i < static_cast<int>(line.size());) {
            // Conditional color rules target the entry name inside its import
            // directive, not every occurrence of that identifier in the file.
            bool coloredEntryName = false;
            if (syntax && line.compare(static_cast<std::size_t>(i), 10, "!#entryuse") == 0) {
                const auto open = line.find('<', static_cast<std::size_t>(i) + 10);
                const auto close = open == std::string::npos ? std::string::npos : line.find('>', open + 1);
                if (open != std::string::npos && close != std::string::npos) {
                    const std::string importedName = trim(line.substr(open + 1, close - open - 1));
                    if (static_cast<std::size_t>(i) == open - (open - static_cast<std::size_t>(i))) {
                        for (const auto& rule : activeConditionalColors) {
                            if (rule.entry == importedName && rule.token == importedName &&
                                static_cast<std::size_t>(i) == line.find("!#entryuse")) {
                                const int tokenStart = static_cast<int>(open + 1);
                                const int tokenEnd = static_cast<int>(close);
                                if (i == tokenStart) {
                                    terminal_.style(rule.color);
                                    for (; i < tokenEnd; ++i) emit(line[i]);
                                    terminal_.reset();
                                    coloredEntryName = true;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            if (coloredEntryName) continue;
            if (syntax && !syntax->lineComment.empty() &&
                line.compare(static_cast<std::size_t>(i), syntax->lineComment.size(), syntax->lineComment) == 0) {
                applyColor("comment");
                while (i < static_cast<int>(line.size())) emit(line[i++]);
                terminal_.reset();
                break;
            }
            if (syntax && syntax->quotes.find(line[i]) != std::string::npos) {
                const char quote = line[i];
                applyColor("string");
                emit(line[i++]);
                while (i < static_cast<int>(line.size())) {
                    const char ch = line[i++];
                    emit(ch);
                    if (ch == quote && (i < 2 || line[i - 2] != '\\')) break;
                }
                terminal_.reset();
                continue;
            }

            // Entry-dependent tokens are enabled only when their entry is imported.
            std::string token;
            if (syntax && matches(activeConditionalTokens, i, token)) {
                applyColor("conditional");
                for (char ch : token) emit(ch);
                i += static_cast<int>(token.size());
                terminal_.reset();
                continue;
            }
            // Configured tokens are matched longest-first, so @%$ wins over @%.
            if (syntax && matches(syntax->specialTokens, i, token)) {
                applyColor("special");
                for (char ch : token) emit(ch);
                i += static_cast<int>(token.size());
                terminal_.reset();
                continue;
            }
            if (syntax && matches(syntax->suffixTokens, i, token)) {
                applyColor("suffix");
                for (char ch : token) emit(ch);
                i += static_cast<int>(token.size());
                terminal_.reset();
                continue;
            }
            if (syntax && matches(syntax->bracketTokens, i, token)) {
                applyColor("bracket");
                for (char ch : token) emit(ch);
                i += static_cast<int>(token.size());
                terminal_.reset();
                continue;
            }
            if (syntax && matches(syntax->mathTokens, i, token)) {
                applyColor("math");
                for (char ch : token) emit(ch);
                i += static_cast<int>(token.size());
                terminal_.reset();
                continue;
            }

            const bool startsNumber = (line[i] >= '0' && line[i] <= '9') ||
                (line[i] == '.' && i + 1 < static_cast<int>(line.size()) &&
                 line[i + 1] >= '0' && line[i + 1] <= '9');
            if (startsNumber) {
                int end = i;
                if (line[end] == '0' && end + 1 < static_cast<int>(line.size()) &&
                    (line[end + 1] == 'x' || line[end + 1] == 'X')) {
                    end += 2;
                    while (end < static_cast<int>(line.size()) &&
                        std::isxdigit(static_cast<unsigned char>(line[end]))) ++end;
                } else {
                    while (end < static_cast<int>(line.size()) && line[end] >= '0' && line[end] <= '9') ++end;
                    if (end < static_cast<int>(line.size()) && line[end] == '.') {
                        ++end;
                        while (end < static_cast<int>(line.size()) && line[end] >= '0' && line[end] <= '9') ++end;
                    }
                    if (end < static_cast<int>(line.size()) && (line[end] == 'e' || line[end] == 'E')) {
                        int exponent = end + 1;
                        if (exponent < static_cast<int>(line.size()) &&
                            (line[exponent] == '+' || line[exponent] == '-')) ++exponent;
                        const int digits = exponent;
                        while (exponent < static_cast<int>(line.size()) &&
                            line[exponent] >= '0' && line[exponent] <= '9') ++exponent;
                        if (exponent > digits) end = exponent;
                    }
                }
                applyColor("number");
                while (i < end) emit(line[i++]);
                terminal_.reset();
                continue;
            }
            if (wordChar(line[i])) {
                int end = i;
                while (end < static_cast<int>(line.size()) && wordChar(line[end])) ++end;
                const std::string word = line.substr(i, end - i);
                if (syntax && syntax->keywords.count(word)) applyColor("keyword");
                else if (isDeclaredVariable(word, syntax)) applyColor("variable");
                while (i < end) emit(line[i++]);
                terminal_.reset();
                continue;
            }
            emit(line[i++]);
        }
        terminal_.reset();
    }

    void render() {
        auto [height, width] = terminal_.size();
        int bodyRows = std::max(1, height - 2);
        int gutter = std::max(4, static_cast<int>(std::to_string(rowOffset_ + height).size()) + 2);
        if (row_ < rowOffset_) rowOffset_ = row_;
        if (row_ >= rowOffset_ + bodyRows) rowOffset_ = row_ - bodyRows + 1;
        int textWidth = std::max(1, width - gutter);
        const int cursorVisualColumn = visualColumn(lines_[row_], col_);
        if (cursorVisualColumn < colOffset_) colOffset_ = cursorVisualColumn;
        if (cursorVisualColumn >= colOffset_ + textWidth)
            colOffset_ = cursorVisualColumn - textWidth + 1;

        terminal_.hideCursor();
        terminal_.move(1, 1); applyColor("status_bar");
        std::string title = " YSEdit " + std::string(dirty_ ? "[+]" : "") + " " + filename_;
        if (static_cast<int>(title.size()) > width) title.resize(width);
        std::cout << title;
        for (int i = static_cast<int>(title.size()); i < width; ++i) std::cout << ' ';
        terminal_.reset();

        for (int screenRow = 0; screenRow < bodyRows; ++screenRow) {
            int fileRow = rowOffset_ + screenRow;
            terminal_.move(screenRow + 2, 1);
            if (fileRow < static_cast<int>(lines_.size())) {
                applyColor("line_number");
                std::string number = std::to_string(fileRow + 1);
                std::cout << std::string(std::max(0, gutter - 1 - static_cast<int>(number.size())), ' ') << number << ' ';
                terminal_.reset();
                drawSyntax(lines_[fileRow], colOffset_, textWidth);
            } else { terminal_.dim(); std::cout << '~'; terminal_.reset(); }
            std::cout << "\x1b[K";
        }

        terminal_.move(height - 1, 1); applyColor("status_bar");
        std::string status = " " + message_;
        if (static_cast<int>(status.size()) > width) status.resize(width);
        std::cout << status;
        for (int i = static_cast<int>(status.size()); i < width; ++i) std::cout << ' ';
        terminal_.reset();

        terminal_.move(height, 1);
        std::string position = " " + std::to_string(row_ + 1) + ":" + std::to_string(col_ + 1) + (dirty_ ? "  Modified" : "  Saved");
        if (static_cast<int>(position.size()) > width) position.resize(width);
        std::cout << position << "\x1b[K";
        terminal_.move(row_ - rowOffset_ + 2, gutter + cursorVisualColumn - colOffset_ + 1);
        terminal_.showCursor();
    }
};
} // namespace

int main(int argc, char** argv) {
    Editor editor(argc > 1 ? argv[1] : "");
    editor.run();
    return 0;
}
