#pragma once

#include <vector>
#include <memory>
#include <expected>
#include <functional>
#include "token/Token.hpp"
#include "ast/Statements.hpp"
#include "ast/Expressions.hpp"
#include "ErrorMsgBuilder.hpp"

struct ParserError {
    Token badToken;
    std::string msg;
};

struct ParserResult {
    std::vector<std::unique_ptr<Stmt>> statements;
    std::vector<ParserError> errors;
};

class Parser {
public:
    explicit Parser(std::vector<Token>);

    ParserResult parse();

private:
    bool parsedAll() const { return _current >= _tokens.size(); }
    
    void synchronize();

    void advance();
    const Token& getPreviousToken() const;
    const Token& getToken() const;
    const Token& getTokenAndAdvance();
    std::string_view getTokenStr() const { return toString(getToken().getType()); }
    
    bool match(Token::Type type) const { return not parsedAll() and getToken().getType() == type; }
    bool matchAndAdvanceIfNeeded(Token::Type);
    bool matchAndAdvanceIfNeeded(const std::vector<Token::Type>&);
    bool matchLookahead(Token::Type curr, Token::Type next);

    void throwParserError(const ErrorMsgBuilder&);

    const Token& consume(Token::Type, const ErrorMsgBuilder&);
    const Token& consumeIdent(const ErrorMsgBuilder&);

    SourceRange makeRange(const Token& start, const Token& end);
    SourceRange makeRange(const AstNode& start, const AstNode& end);
    SourceRange makeRange(const Token& start, const AstNode& end);

    std::unique_ptr<Stmt> parseStatement();
    std::unique_ptr<Stmt> parseDefinition();
    std::unique_ptr<Stmt> parseFunctionDefinition(std::string_view funcIdent);
    std::unique_ptr<Stmt> parseVarDefinition();
    std::unique_ptr<Stmt> parseBlock(std::string_view blockIdent);
    std::unique_ptr<Stmt> parseReturn();
    std::unique_ptr<Stmt> parseIf();
    std::unique_ptr<Stmt> parseLoop();
    std::unique_ptr<Stmt> parseRepeat();
    std::unique_ptr<Stmt> parseImport();
    std::unique_ptr<Stmt> parseStructDeclaration();
    std::unique_ptr<Stmt> parseReassign(std::unique_ptr<Expr> target, const Token& startToken);

    std::unique_ptr<Expr> parseExpression();
    std::unique_ptr<Expr> parseOr();
    std::unique_ptr<Expr> parseAnd();
    std::unique_ptr<Expr> parseEquality();
    std::unique_ptr<Expr> parseComparison();
    std::unique_ptr<Expr> parseInstance();
    std::unique_ptr<Expr> parsePrimary();
    std::unique_ptr<Expr> parseTerm();
    std::unique_ptr<Expr> parseFactor();
    std::unique_ptr<Expr> parseFunctionCall(std::unique_ptr<Expr> callee);
    std::unique_ptr<Expr> parseUnary();

    const std::vector<Token> _tokens;
    size_t _current{0ull};
    std::uint32_t _blockDepth{0u};
};
