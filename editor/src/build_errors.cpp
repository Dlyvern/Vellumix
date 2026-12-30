#include "build_errors.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <optional>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    static std::string_view trim(std::string_view text)
    {
        constexpr std::string_view k_spaces = " \t\r";

        const size_t start = text.find_first_not_of(k_spaces);
        return start == std::string_view::npos ? std::string_view() : text.substr(start, text.find_last_not_of(k_spaces) - start + 1);
    }

    static std::optional<uint32_t> readNumber(std::string_view text)
    {
        uint32_t number{0};
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
        return error == std::errc{} && end == text.data() + text.size() ? std::optional(number) : std::nullopt;
    }

    static void readCompilerPlace(std::string_view place, BuildError& error)
    {
        const size_t start = place.ends_with(')') ? place.rfind('(') : place.rfind(':', place.rfind(':') - 1);

        if(start == std::string_view::npos)
            return;

        const std::string_view numbers = place.substr(start + 1);

        if(const std::optional<uint32_t> line = readNumber(numbers.substr(0, numbers.find_first_of(",:)"))))
        {
            error.file = trim(place.substr(0, start));
            error.line = *line;
        }
    }

    static void readCMakePlace(std::string_view place, BuildError& error)
    {
        const size_t end = place.rfind(" (");
        const size_t colon = place.rfind(':', end);

        if(end == std::string_view::npos || colon == std::string_view::npos)
            return;

        if(const std::optional<uint32_t> line = readNumber(place.substr(colon + 1, end - colon - 1)))
        {
            error.file = trim(place.substr(0, colon));
            error.line = *line;
        }
    }

    static std::optional<BuildError> readCompilerError(std::string_view line)
    {
        constexpr std::array<std::string_view, 2> k_markers{": error", ": fatal error"};

        for(const std::string_view marker : k_markers)
        {
            const size_t start = line.find(marker);

            if(start == std::string_view::npos)
                continue;

            const std::string_view rest = line.substr(start + marker.size());
            const size_t colon = rest.find(": ");

            if(colon == std::string_view::npos)
                continue;

            const std::string_view code = trim(rest.substr(0, colon));
            std::string_view text = trim(rest.substr(colon + 1));

            if(text.ends_with("proj]"))
                text = trim(text.substr(0, text.rfind(" [")));

            BuildError error;
            readCompilerPlace(trim(line.substr(0, start)), error);
            error.text = code.empty() ? std::string(text) : std::format("{} ({})", text, code);
            return error;
        }

        return std::nullopt;
    }

    std::string BuildError::getPlace() const
    {
        return line > 0 ? std::format("{}:{}", file, line) : file;
    }

    std::vector<BuildError> readBuildErrors(std::string_view output)
    {
        constexpr std::string_view k_cmakeError = "CMake Error";
        constexpr std::string_view k_cmakeErrorAt = "CMake Error at ";
        constexpr std::string_view k_callStack = "Call Stack";

        std::vector<BuildError> errors;
        bool isInCMakeError = false;
        bool isInCallStack = false;

        while(!output.empty())
        {
            const size_t end = std::min(output.find('\n'), output.size());
            const std::string_view line = output.substr(0, end);
            const std::string_view text = trim(line);
            output.remove_prefix(std::min(end + 1, output.size()));

            if(text.empty())
                continue;

            if(text.starts_with(k_cmakeError))
            {
                isInCMakeError = true;
                isInCallStack = false;
                errors.emplace_back();

                if(text.starts_with(k_cmakeErrorAt))
                    readCMakePlace(text.substr(k_cmakeErrorAt.size()), errors.back());
                else
                    errors.back().text = trim(text.substr(std::min(text.find(": "), text.size() - 1) + 1));

                continue;
            }

            if(isInCMakeError && text.starts_with(k_callStack))
            {
                isInCallStack = true;
                continue;
            }

            isInCMakeError = isInCMakeError && line.starts_with("  ");

            if(isInCMakeError && isInCallStack)
                readCMakePlace(text, errors.back());
            else if(isInCMakeError)
                errors.back().text += (errors.back().text.empty() ? "" : " ") + std::string(text);
            else if(std::optional<BuildError> error = readCompilerError(line))
                errors.push_back(std::move(*error));
        }

        std::vector<BuildError> different;

        for(BuildError& error : errors)
            if(std::ranges::find(different, error) == different.end())
                different.push_back(std::move(error));

        return different;
    }
} //namespace vlx::editor
