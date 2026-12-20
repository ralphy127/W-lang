#include "Token.hpp"
#include <array>
#include <stdexcept>
#include <string_view>

Token::Token(
    Type type,
    FileId fileId,
    std::uint32_t line,
    std::uint32_t column,
    Value val,
    std::uint32_t length)
    : _value{val}
    , _fileId{fileId}
    , _type{type}
    , _line{line}
    , _column{column}
    , _length{length} {}

std::string_view toString(Token::Type type) {
    static constexpr std::array<
        std::string_view,
        static_cast<size_t>(Token::Type::TypesCount)>
        strings {
            "Unknown",
            "Eof",
            "Func",
            "Var",
            "Return",
            "If",
            "Elif",
            "Else",
            "Break",
            "While",
            "Repeat",
            "Import",
            "Greater",
            "Less",
            "Equal",
            "NotEqual",
            "And",
            "Or",
            "Ident",
            "Null",
            "True",
            "False",
            "Int",
            "Float",
            "String",
            "LParen",
            "RParen",
            "LBrace",
            "RBrace",
            "LBracket",
            "RBracket",
            "Semi",
            "BrSemi",
            "Colon",
            "Comma",
            "Dot",
            "Assign",
            "Reassign",
            "Struct",
            "Field",
            "Method",
            "Instance",
            "Incr",
            "Plus",
            "Minus",
            "Multiply",
            "Divide"
    };
    return strings[static_cast<size_t>(type)];
}

std::string_view toSourceString(Token::Type type) {
    static constexpr std::array<
        std::string_view,
        static_cast<size_t>(Token::Type::TypesCount)>
        sourceString {
            "<unknown>",
            "<eof>",
            "gig",
            "stash",
            "yeet",
            "perhaps",
            "or_whatever",
            "screw_it",
            "rage_quit",
            "do_until_bored",
            "spin_around",
            "summon",
            "bigger_ish",
            "tiny_ish",
            "looks_like",
            "kinda_sus",
            "also",
            "either",
            "<identifier>",
            "ghosted",
            "totally",
            "nah",
            "solid",
            "change",
            "yap",
            "(",
            ")",
            "{",
            "}",
            "[",
            "]",
            "...",
            "!!!",
            ":",
            ",",
            ".",
            "about",
            "might_be",
            "crew",
            "packing",
            "hustle",
            "recruit",
            "pump_it",
            "with",
            "without",
            "times",
            "over",
    };
    return sourceString[static_cast<size_t>(type)];
}
