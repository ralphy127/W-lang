#include "Parser.hpp"
#include "ast/Statements.hpp"
#include "parser/ErrorMsgBuilder.hpp"
#include "token/Token.hpp"
#include "utils/Logging.hpp"
#include "ast/LValue.hpp"
#include "errors/InternalError.hpp"
#include <format>
#include <algorithm>
#include <memory>
#include <string_view>

Parser::Parser(std::vector<Token> tokens)
    : _tokens{std::move(tokens)} {}

ParserResult Parser::parse() {
    LOG_INFO << "Starting parse with " << _tokens.size() << " tokens";
    std::vector<std::unique_ptr<Stmt>> statements{};
    std::vector<ParserError> errors{};

    while (not parsedAll()) {
        try {
            statements.push_back(unwrap(parseDefinition()));
            LOG_DEBUG << "Parsed definition, total statements: " << statements.size();
        }
        catch(ParserError error) {
            LOG_ERROR << std::format("Parse error at line {}, column {}: {}",
                error.badToken.getLine(), error.badToken.getColumn(), error.msg);
            errors.emplace_back(std::move(error));
            synchronize();
        }
        catch(const std::exception& e) {
            LOG_ERROR << "Unexpected exception: " << e.what();
            errors.emplace_back(getToken(), e.what());
            synchronize();
        }
    }

    LOG_INFO << std::format(
        "Parsing complete: {} statements, {} errors", statements.size(), errors.size());
    return {std::move(statements), std::move(errors)};
}

static bool isSafeToContinue(Token::Type tokenType) {
    switch (tokenType) {
        case Token::Type::Func:
        case Token::Type::Var:
        case Token::Type::If:
        case Token::Type::Elif:
        case Token::Type::Else:
        case Token::Type::Break:
        case Token::Type::Loop:
        case Token::Type::Repeat:
        case Token::Type::Import:
        case Token::Type::Struct:
        case Token::Type::Instance:
        case Token::Type::Ident:
        case Token::Type::Int:
        case Token::Type::Float:
        case Token::Type::String:
        case Token::Type::True:
        case Token::Type::False:
        case Token::Type::Null:
        case Token::Type::LParen:
        case Token::Type::LBracket:
        case Token::Type::Incr:
        case Token::Type::Return:
            return true;
        default:
            return false;
    }
}

void Parser::synchronize() {
    if (parsedAll()) {
        return;
    }

    advance();

    while (not parsedAll()) {
        const auto tokenType = getToken().getType();

        if (_blockDepth == 0u and isSafeToContinue(tokenType)) {
            return;
        }

        advance();
    }
}

void Parser::advance() {
    if (match(Token::Type::LBrace)) {
        ++_blockDepth;
    }
    else if (match(Token::Type::RBrace) and _blockDepth > 0u) {
        --_blockDepth;
    }
    ++_current;
}

const Token& Parser::getPreviousToken() const {
    ensure(_current > 0ull, "Cannot get previous token");
    return _tokens[_current - 1ull];
}

const Token& Parser::getToken() const {
    ensure(not parsedAll(), "Cannot get current token");
    return _tokens[_current];
}

const Token& Parser::getTokenAndAdvance() {
    advance();
    return getPreviousToken();
}

bool Parser::matchLookahead(Token::Type curr, Token::Type next) {
    return match(curr) and
        _current + 1ull < _tokens.size() and
        next == _tokens[_current + 1ull].getType();
}

bool Parser::matchAndAdvanceIfNeeded(Token::Type type) {
    if (match(type)) {
        advance();
        return true;
    }
    return false;
}

bool Parser::matchAndAdvanceIfNeeded(const std::vector<Token::Type>& types) {
    const auto startPos = _current;
    const auto startBlockDepth = _blockDepth;
    for (const auto type : types) {
        if (not parsedAll() and not match(type)) {
            _current = startPos;
            _blockDepth = startBlockDepth;
            return false;
        }
        advance();
    }
    return true;
}

void Parser::throwParserError(const ErrorMsgBuilder& errorMessageBuilder) {
    auto errorMsg = errorMessageBuilder.build();
    LOG_ERROR << "Throwing parser error: " << errorMsg;
    const auto& errorToken = parsedAll() ? getPreviousToken() : getToken();
    throw ParserError{errorToken, std::move(errorMsg)};
}

const Token& Parser::consume(
    Token::Type type,
    const ErrorMsgBuilder& errorMessageBuilder) {

    if (not match(type)) {
        throwParserError(errorMessageBuilder);
    }
    LOG_DEBUG << std::format("Consuming token: {} at token: {}", toString(type), getTokenStr());
    return getTokenAndAdvance();
}

const Token& Parser::consumeIdent(const ErrorMsgBuilder& errorMessageBuilder) {
    const auto& identToken = consume(Token::Type::Ident, errorMessageBuilder);
    if (not identToken.valueIs<std::string>()) {
        throwParserError(ErrorMsgBuilder::expected("yapping"));
    }
    return identToken;
}

SourceRange Parser::makeRange(const Token& start, const Token& end) {
    return {
        start.getFileId(),
        SourcePosition{start.getLine(), start.getColumn()},
        SourcePosition{end.getLine(), end.getColumn() + end.getLength()}};
}

SourceRange Parser::makeRange(const AstNode& start, const AstNode& end) {
    const auto& startRange = start.getSrcRange();
    return {startRange.fileId, startRange.start, end.getSrcRange().end};
}

SourceRange Parser::makeRange(const Token& start, const AstNode& end) {
    return {start.getFileId(), {start.getLine(), start.getColumn()}, end.getSrcRange().end};
}

std::unique_ptr<Stmt> Parser::parseStatement() {
    LOG_DEBUG << "parseStatement() called at token: " << getTokenStr();
    if (matchAndAdvanceIfNeeded(Token::Type::If)) { 
        LOG_DEBUG << "Detected If statement";
        return parseIf();
    }
    if (matchAndAdvanceIfNeeded(Token::Type::Loop)) {
        LOG_DEBUG << "Detected loop statement";
        return parseLoop();
    }
    if (matchAndAdvanceIfNeeded(Token::Type::Repeat)) {
        LOG_DEBUG << "Detected repeat statement";
        return parseRepeat();
    }
    if (matchAndAdvanceIfNeeded(Token::Type::Import)) {
        LOG_DEBUG << "Detected import statement";
        return parseImport();
    }
    if(matchAndAdvanceIfNeeded(Token::Type::Struct)) {
        LOG_DEBUG << "Detected struct declaration statement";
        return parseStructDeclaration();
    }
    if (matchAndAdvanceIfNeeded(Token::Type::Break)) {
        LOG_DEBUG << "Detected break statement";
        const auto& breakToken = getPreviousToken();
        const auto& semiToken = consume(
            Token::Type::BrSemi,
            ErrorMsgBuilder::expected("!!!").after("rage_quit"));
        return std::make_unique<BreakStmt>(makeRange(breakToken, semiToken));
    }
    if (matchAndAdvanceIfNeeded(Token::Type::Return)) {
        LOG_DEBUG << "Detected Return statement";
        return parseReturn();
    }
    const auto& firstToken = getToken();
    auto expr = parseExpression();
    if (not expr) {
        LOG_WARN << "Returning nullptr in parseStatement()";
        return nullptr;
    }

    if (matchAndAdvanceIfNeeded(Token::Type::Reassign)) {
        return parseReassign(std::move(expr), firstToken);
    }

    const auto& semiToken = consume(
        Token::Type::Semi, ErrorMsgBuilder::expected("...").after("expression"));
    
    return std::make_unique<ExpressionStmt>(std::move(expr), makeRange(firstToken, semiToken));
}

std::unique_ptr<Stmt> Parser::parseDefinition() {
    LOG_DEBUG << "parseDefinition() called at token: " << getTokenStr();
    if (matchAndAdvanceIfNeeded(Token::Type::Func)) {
        return parseFunctionDefinition("gig");
    }
    if (matchAndAdvanceIfNeeded(Token::Type::Var)) {
        return parseVarDefinition();
    }

    auto statement = parseStatement();
    if (not statement) {
        throw ParserError{getToken(), "Witchcraft"};
    }

    return statement;
}

std::unique_ptr<Stmt> Parser::parseFunctionDefinition(std::string_view funcIdent) {
    LOG_DEBUG << "Parsing function definition starting at token: " << getTokenStr();
    const auto& funcIdentToken = getPreviousToken();
    const auto& nameToken = consumeIdent(ErrorMsgBuilder::expected("name").after(funcIdent));
    const auto& name = nameToken.getValue<std::string>();
    LOG_DEBUG << "Function name: " << name;

    consume(
        Token::Type::LParen,
        ErrorMsgBuilder::expected("(").after(std::format("{} name", funcIdent)));

    std::vector<Token> parameters{};
    if (not match(Token::Type::RParen)) {
        LOG_DEBUG << "Parsing function parameters";
        do {
            parameters.push_back(consume(
                Token::Type::Ident,
                ErrorMsgBuilder::expected(std::format("{} unit name", funcIdent)).after(",")));
            LOG_DEBUG << "Added function parameter: " << parameters.back().getValue<std::string>();
        }
        while (matchAndAdvanceIfNeeded(Token::Type::Comma));
    }
    LOG_DEBUG << "Function has " << parameters.size() << " parameter(s)";

    consume(
        Token::Type::RParen,
        ErrorMsgBuilder::expected(")").after(std::format("{} units", funcIdent)));

    auto body = unwrap(parseBlock(funcIdent));
    auto srcRange = makeRange(funcIdentToken, *body);

    LOG_DEBUG << "Successfully parsed function definition for '" << name << "'";
    return std::make_unique<FunctionStmt>(
        nameToken, std::move(parameters), std::move(body), srcRange);
}

std::unique_ptr<Stmt> Parser::parseVarDefinition() {
    LOG_DEBUG << "Parsing variable definition starting at token: " << getTokenStr();
    const auto& stashToken = getPreviousToken();
    const auto& nameToken = consumeIdent(ErrorMsgBuilder::expected("name").after("stash"));
    const auto& name = nameToken.getValue<std::string>();

    std::unique_ptr<Expr> initializer{nullptr};
    if (matchAndAdvanceIfNeeded(Token::Type::Assign)) {
        LOG_DEBUG << "Parsing initializer for variable " << name;
        initializer = unwrap(parseExpression());
    }
    else if (matchAndAdvanceIfNeeded(Token::Type::Field)) {
        LOG_DEBUG << "Parsing initializer as a struct instance for variable" << name;
        initializer = parseInstance();
    }
    else {
        LOG_DEBUG << "Creating default initializer for variable " << name;
        initializer = std::make_unique<LiteralExpr>(
            Token{
                Token::Type::Null,
                nameToken.getFileId(),
                nameToken.getLine(),
                nameToken.getColumn()},
            makeRange(nameToken, nameToken));
    }

    const auto& semiToken = consume(
        Token::Type::Semi,
        ErrorMsgBuilder::expected("...").after("stashed item"));
    LOG_DEBUG << std::format(
        "Successfully parsed variable definition for '{}'", name);
    return std::make_unique<VarDefinitionStmt>(
        nameToken, std::move(initializer), makeRange(stashToken, semiToken));
}

std::unique_ptr<Stmt> Parser::parseBlock(std::string_view blockIdent) {
    LOG_DEBUG << std::format(
        "Parsing block ({}) starting at token: {}", blockIdent, getTokenStr());
    const auto& lbraceToken = consume(
        Token::Type::LBrace,
        ErrorMsgBuilder::expected("{").need(
            std::format("it to open a code snippet for {}", blockIdent)));

    std::vector<std::unique_ptr<Stmt>> statements{};
    while (not match(Token::Type::RBrace) and not parsedAll()) {
        statements.push_back(unwrap(parseDefinition()));
    }
    LOG_DEBUG << std::format("Parsed {} statement(s) in block", statements.size());

    const auto& rbraceToken = consume(
        Token::Type::RBrace,
        ErrorMsgBuilder::unclosed("{").need(
            std::format("}} to close the code snippet for {}", blockIdent)));

    LOG_DEBUG << "Block parsed with " << statements.size() << " statement(s)";
    return std::make_unique<BlockStmt>(std::move(statements), makeRange(lbraceToken, rbraceToken));
}

std::unique_ptr<Stmt> Parser::parseReturn() {
    const auto& returnToken = getPreviousToken();
    LOG_DEBUG << "Parsing return statement at token: " << getTokenStr();
    if (match(Token::Type::Semi)) {
        const auto& semiToken = getTokenAndAdvance();
        LOG_DEBUG << "Return statement with no value (implicit null)";
        return std::make_unique<ReturnStmt>(
            std::make_unique<LiteralExpr>(
                Token{
                    Token::Type::Null,
                    semiToken.getFileId(),
                    semiToken.getLine(),
                    semiToken.getColumn()},
                makeRange(semiToken, semiToken)),
            makeRange(returnToken, semiToken));
    }

    LOG_DEBUG << "Parsing return value expression";
    auto value = parseExpression();
    if (not value) {
        throwParserError(ErrorMsgBuilder::expected("something").after("yeet"));
    }

    const auto& semiToken = consume(
        Token::Type::Semi, ErrorMsgBuilder::expected("...").after("yeeting thingy"));

    LOG_DEBUG << "Return statement parsed successfully";
    return std::make_unique<ReturnStmt>(std::move(value), makeRange(returnToken, semiToken));
}

std::unique_ptr<Stmt> Parser::parseIf() {
    LOG_DEBUG << "Parsing 'perhaps' statement";
    const auto& ifToken = getPreviousToken();
    consume(Token::Type::LParen, ErrorMsgBuilder::expected("(").after("perhaps"));

    auto ifCondition = parseExpression();
    if (not ifCondition) {
        throwParserError(ErrorMsgBuilder::expected("valid vibe"));
    }
    consume(Token::Type::RParen, ErrorMsgBuilder::expected(")").after("perhaps vibe"));

    auto ifBody = unwrap(parseBlock("perhaps"));

    std::vector<ElseIfClause> elIfClauses{};
    while (not parsedAll() and matchAndAdvanceIfNeeded(Token::Type::Elif)) {
        consume(Token::Type::LParen, ErrorMsgBuilder::expected("(").after("or_whatever"));
        auto elifCondition = parseExpression();
        if (not elifCondition) {
            throwParserError(ErrorMsgBuilder::expected("valid vibe"));
        }
        consume(Token::Type::RParen, ErrorMsgBuilder::expected(")").after("or_whatever vibe"));
        auto elifBody = unwrap(parseBlock("or_whatever"));

        elIfClauses.emplace_back(std::move(elifCondition), std::move(elifBody));
    }
    LOG_DEBUG << std::format("Parsed {} elif clause(s)", elIfClauses.size());

    std::unique_ptr<Stmt> elseClause{nullptr};
    if (not parsedAll() and matchAndAdvanceIfNeeded(Token::Type::Else)) {
        LOG_DEBUG << "Detected else clause";
        elseClause = parseBlock("screw_it");
    }

    const auto& lastToken = getPreviousToken();

    LOG_DEBUG << "If statement parsed successfully";
    return std::make_unique<IfStmt>(
        makeRange(ifToken, lastToken),
        std::move(ifCondition),
        std::move(ifBody),
        std::move(elIfClauses),
        std::move(elseClause)
    );
}

std::unique_ptr<Stmt> Parser::parseLoop() {
    LOG_DEBUG << "Parsing 'do_until_bored' statement";
    const auto& loopToken = getPreviousToken();
    auto body = unwrap(parseBlock("do_until_bored"));
    auto srcRange = makeRange(loopToken, *body);

    LOG_DEBUG << "Successfully parsed 'do_until_bored' statement";
    return std::make_unique<LoopStmt>(std::move(body), srcRange);
}

std::unique_ptr<Stmt> Parser::parseRepeat() {
    LOG_DEBUG << "Parsing 'repeat' statement";
    const auto& loopToken = getPreviousToken();
    consume(Token::Type::LParen, ErrorMsgBuilder::expected("(").after("repeat"));
    auto countExpr = parseExpression();
    if (not countExpr) {
        throwParserError(ErrorMsgBuilder::expected("repeat counter").after("("));
    }
    consume(Token::Type::RParen, ErrorMsgBuilder::expected(")").after("repeat counter"));

    auto body = unwrap(parseBlock("spin_around"));

    auto srcRange = makeRange(loopToken, *body);

    LOG_DEBUG << "Successfully parsed 'repeat' statement";
    return std::make_unique<RepeatStmt>(std::move(countExpr), std::move(body), srcRange);
}

std::unique_ptr<Stmt> Parser::parseImport() {
    LOG_DEBUG << "Parsing 'summon' statement";
    const auto& importToken = getPreviousToken();
    const auto& moduleToken = consume(
        Token::Type::Ident, ErrorMsgBuilder::expected("hub name").after("summon"));
    const auto& semiToken = consume(
        Token::Type::Semi, ErrorMsgBuilder::expected("...").after("hub import"));
    LOG_DEBUG << std::format(
        "Successfully parsed 'summon' statement for module '{}'",
        moduleToken.getValue<std::string>());
    return std::make_unique<ImportStmt>(moduleToken, makeRange(importToken, semiToken));
}

std::unique_ptr<Stmt> Parser::parseStructDeclaration() {
    LOG_DEBUG << "Parsing 'crew' statement";
    const auto& structToken = getPreviousToken();
    const auto& nameToken = consumeIdent(ErrorMsgBuilder::expected("name").after("crew"));
    LOG_DEBUG << "Struct name: " + nameToken.getValue<std::string>();
    consume(Token::Type::LBrace, ErrorMsgBuilder::expected("{").after("crew name"));

    std::vector<Token> fields{};
    if (matchAndAdvanceIfNeeded(Token::Type::Field)) {
        do {
            fields.push_back(
                consumeIdent(ErrorMsgBuilder::expected("crew member name").after(",")));
        } while (matchAndAdvanceIfNeeded(Token::Type::Comma));
        consume(Token::Type::Semi, ErrorMsgBuilder::expected("...").after("crew members"));
    }
    LOG_DEBUG << std::format("Parsed {} fields", fields.size());

    std::unordered_map<std::string, std::unique_ptr<Stmt>> methods{};
    while (matchAndAdvanceIfNeeded(Token::Type::Method)) {
        const auto& methodNameToken = getToken();
        if (methodNameToken.getType() != Token::Type::Ident or not 
            methodNameToken.valueIs<std::string>()) {

            throwParserError(ErrorMsgBuilder::expected("name").after("hustle"));
        }
        methods.emplace(methodNameToken.getValue<std::string>(), parseFunctionDefinition("hustle"));
    }
    LOG_DEBUG << std::format("Parsed {} methods", methods.size());

    if (not parsedAll() and not match(Token::Type::RBrace)) {
        throwParserError(
            ErrorMsgBuilder::expected("'packing', 'hustle' or '}'")
            .after("inside crew assembly")
        );
    }

    const auto& rBraceToken = consume(
        Token::Type::RBrace,
        ErrorMsgBuilder::unclosed("{").need("} to close the code snippet for crew assembly"));

    LOG_DEBUG << "Succesfully parsed struct definition for: " + nameToken.getValue<std::string>();
    return std::make_unique<StructStmt>(
        nameToken,
        std::move(fields),
        std::move(methods),
        makeRange(structToken, rBraceToken));
}

std::unique_ptr<Stmt> Parser::parseReassign(std::unique_ptr<Expr> target, const Token& startToken) {
    LOG_DEBUG << "parseReassign() called at token: " << getTokenStr();
    auto value = unwrap(parseExpression());
    if (not target->getLValueOpt().has_value()) {
        throwParserError(ErrorMsgBuilder::cannot("restash this thing"));
    }

    const auto& semiToken = consume(
        Token::Type::Semi, ErrorMsgBuilder::expected("...").after("restashing"));
    return std::make_unique<ReassignStmt>(
        unwrap(std::move(target)), std::move(value), makeRange(startToken, semiToken));
}

std::unique_ptr<Expr> Parser::parseExpression() {
    LOG_DEBUG << "parseExpression() called at token: " << getTokenStr();
    if (auto expr = parseOr()) {
        LOG_DEBUG << "Expression parsed successfully";
        return expr;
    }
    LOG_WARN << "Expected an expression at token: " << getTokenStr() << " - returning null";
    return nullptr;
}

std::unique_ptr<Expr> Parser::parseOr() {
    LOG_DEBUG << "parseOr() called at token: " << getTokenStr();
    auto left = parseAnd();
    if (not left) {
        return nullptr;
    }

    while (not parsedAll()) {
        const auto& token = getToken();
        const auto tokenType = token.getType();
        if (tokenType != Token::Type::Or) {
            break;
        }
        advance();
        auto right = parseAnd();
        if (not right) {
            throwParserError(
                ErrorMsgBuilder::expected("right side").after(toSourceString(tokenType)));
        }
        auto srcRange = makeRange(*left, *right);
        LOG_DEBUG << "Parsed logical or expression successfully";
        left = std::make_unique<LogicalExpr>(
            std::move(left),
            token,
            std::move(right),
            srcRange
        );
    }

    LOG_DEBUG << "No more or operators, returning expression";
    return left;
}

std::unique_ptr<Expr> Parser::parseAnd() {
    LOG_DEBUG << "parseAnd() called at token: " << getTokenStr();
    auto left = parseEquality();
    if (not left) {
        return nullptr;
    }

    while (not parsedAll()) {
        const auto& token = getToken();
        const auto tokenType = token.getType();
        if (tokenType != Token::Type::And) {
            break;
        }
        advance();
        auto right = parseEquality();
        if (not right) {
            throwParserError(
                ErrorMsgBuilder::expected("right side").after(toSourceString(tokenType)));
        }
        auto srcRange = makeRange(*left, *right);
        LOG_DEBUG << "Parsed logical and expression successfully";
        left = std::make_unique<LogicalExpr>(
            std::move(left),
            token,
            std::move(right),
            srcRange);
    }

    LOG_DEBUG << "No more and operators, returning expression";
    return left;
}

std::unique_ptr<Expr> Parser::parseInstance() {
    LOG_DEBUG << "parseInstance() called at token: " << getTokenStr();
    if (not matchAndAdvanceIfNeeded(Token::Type::Instance)) {
        return parsePrimary();
    }

    const auto& instanceToken = getPreviousToken();
    const auto& nameToken = consumeIdent(ErrorMsgBuilder::expected("crew name").after("recruit"));
    LOG_DEBUG << "Parsing struct instance for: " << nameToken.getValue<std::string>();
    std::vector<std::unique_ptr<Expr>> arguments{};
    if (not match(Token::Type::Semi)) {
        consume(
            Token::Type::Field,
            ErrorMsgBuilder::expected("packing or ...").after("recruiting crew name"));
        do {
            arguments.push_back(unwrap(parseExpression()));
        } while (matchAndAdvanceIfNeeded(Token::Type::Comma));
    }

    const auto srcRange =
        arguments.empty() ?
        makeRange(instanceToken, nameToken) :
        makeRange(instanceToken, *(arguments.back()));
    
    LOG_DEBUG << std::format("Parsed {} struct instance arguments", arguments.size());
    return std::make_unique<StructInstanceExpr>(
        nameToken,
        std::move(arguments),
        srcRange);
}

std::unique_ptr<Expr> Parser::parsePrimary() {
    LOG_DEBUG << "parsePrimary() called at token: " << getTokenStr();
    const auto& token = getToken();
    const auto& tokenType = token.getType();
    const bool isLiteral =
        tokenType == Token::Type::Null or
        tokenType == Token::Type::Int or
        tokenType == Token::Type::Float or
        tokenType == Token::Type::String or
        tokenType == Token::Type::True or
        tokenType == Token::Type::False;

    if (isLiteral) {
        LOG_DEBUG << "Parsed literal expression: " << toString(token.getType());
        advance();
        return std::make_unique<LiteralExpr>(token, makeRange(token, token));
    }

    if (match(Token::Type::Ident)) {
        const auto& nameToken = getTokenAndAdvance();
        if (not nameToken.valueIs<std::string>()) {
            throwParserError(ErrorMsgBuilder::expected("yapping"));
        }

        std::unique_ptr<Expr> expr = std::make_unique<VariableExpr>(
            nameToken, makeRange(nameToken, nameToken));

        while (not parsedAll()) {
            if (matchAndAdvanceIfNeeded(Token::Type::Dot)) {
                const auto& propertyToken = consume(
                    Token::Type::Ident, ErrorMsgBuilder::expected("something").after("."));
                expr = std::make_unique<DotExpr>(
                    std::move(expr), propertyToken, makeRange(nameToken, propertyToken));
            }
            else if (matchAndAdvanceIfNeeded(Token::Type::LParen)) {
                expr = unwrap(parseFunctionCall(std::move(expr))); 
            }
            else {
                break;
            }
        }

        LOG_DEBUG << "Parsed variable/call/dot expression";
        return expr;
    }

    if (matchAndAdvanceIfNeeded(Token::Type::LParen)) {
        LOG_DEBUG << "Parsing grouped expression";
        auto expr = unwrap(parseExpression());
        consume(Token::Type::RParen, ErrorMsgBuilder::unclosed("(").need(")"));
        return expr;
    }

    if (match(Token::Type::LBracket)) {
        LOG_DEBUG << "Parsing vector";
        const auto& lbracketToken = getTokenAndAdvance();
        std::vector<std::unique_ptr<Expr>> elements{};
        if (not match(Token::Type::RBracket)) {
            do {
                elements.push_back(unwrap(parseExpression()));
            } while (matchAndAdvanceIfNeeded(Token::Type::Comma));
        }
        const auto& rbracketToken = consume(
            Token::Type::RBracket, ErrorMsgBuilder::expected("]").after("lineup places"));
        LOG_DEBUG << std::format("Parsed vector with {} elements", elements.size());
        return std::make_unique<VectorExpr>(
            std::move(elements),
            makeRange(lbracketToken, rbracketToken));
    }

    LOG_DEBUG << "No primary expression matched at current token";
    return nullptr;
}

std::unique_ptr<Expr> Parser::parseEquality() {
    LOG_DEBUG << "parseEquality() called at token: " << getTokenStr();
    auto left = parseComparison();
    if (not left) {
        return nullptr;
    }

    if (not parsedAll()) {
        const auto& token = getToken();
        const auto tokenType = token.getType();
        if (tokenType == Token::Type::Equal or tokenType == Token::Type::NotEqual) {
            advance();
            auto right = parseComparison();
            if (not right) {
                throwParserError(
                    ErrorMsgBuilder::expected("right side").after(toSourceString(tokenType)));
            }
            auto srcRange = makeRange(*left, *right);
            LOG_DEBUG << "Parsed equality binary expression successfully";
            return make_unique<BinaryExpr>(std::move(left), token, std::move(right), srcRange);
        }
    }

    LOG_DEBUG << "No equality operator matched, returning left operand";
    return left;
}

std::unique_ptr<Expr> Parser::parseComparison() {
    LOG_DEBUG << "parseComparison() called at token: " << getTokenStr();
    auto left = parseTerm();
    if (not left) {
        return nullptr;
    }

    if (not parsedAll()) {
        const auto& token = getToken();
        const auto tokenType = token.getType();
        if (tokenType == Token::Type::Greater or tokenType == Token::Type::Less) {
            advance();
            auto right = parseTerm();
            if (not right) {
                throwParserError(
                    ErrorMsgBuilder::expected("right side").after(toSourceString(tokenType)));
            }
            auto srcRange = makeRange(*left, *right);
            LOG_DEBUG << "Parsed comparison binary expression successfully";
            return std::make_unique<BinaryExpr>(std::move(left), token, std::move(right), srcRange);
        }
    }

    LOG_DEBUG << "No comparison operator matched, returning left operand";
    return left;
}

std::unique_ptr<Expr> Parser::parseTerm() {
    LOG_DEBUG << "parseTerm() called at token: " << getTokenStr();
    auto left = parseFactor();
    if (not left) {
        return nullptr;
    }

    while (not parsedAll()) {
        const auto& token = getToken();
        const auto tokenType = token.getType();
        if (tokenType == Token::Type::Plus or tokenType == Token::Type::Minus) {
            advance();
            auto right = parseFactor();
            if (not right) {
                throwParserError(
                    ErrorMsgBuilder::expected("right side").after(toSourceString(tokenType)));
            }
            auto srcRange = makeRange(*left, *right);
            left = std::make_unique<BinaryExpr>(std::move(left), token, std::move(right), srcRange);
        }
        else {
            break;
        }
    }

    LOG_DEBUG << "No term operator matched, returning left operand";
    return left;
}

std::unique_ptr<Expr> Parser::parseFactor() {
    LOG_DEBUG << "parseFactor() called at token: " << getTokenStr();
    auto left = parseUnary();
    if (not left) {
        return nullptr;
    }

    while (not parsedAll()) {
        const auto& token = getToken();
        const auto tokenType = token.getType();
        if (tokenType == Token::Type::Multiply or tokenType == Token::Type::Divide) {
            advance();
            auto right = parseUnary();
            if (not right) {
                throwParserError(
                    ErrorMsgBuilder::expected("right side").after(toSourceString(tokenType)));
            }
            auto srcRange = makeRange(*left, *right);
            left = std::make_unique<BinaryExpr>(std::move(left), token, std::move(right), srcRange);
        }
        else {
            break;
        }
    }

    LOG_DEBUG << "No factor operator matched, returning left operand";
    return left;
}

std::unique_ptr<Expr> Parser::parseFunctionCall(std::unique_ptr<Expr> callee) {
    LOG_DEBUG << "Parsing function call arguments...";
    const auto& lParenToken = getPreviousToken();
    std::vector<std::unique_ptr<Expr>> arguments{};

    if (not match(Token::Type::RParen)) {
        do {
            arguments.push_back(unwrap(parseExpression()));
        } while (matchAndAdvanceIfNeeded(Token::Type::Comma));
    }
    const auto& rParenToken = consume(
        Token::Type::RParen,
        ErrorMsgBuilder::expected(")").after("units"));
                
    LOG_DEBUG << std::format("Parsed function call with {} arguments", arguments.size());
    return std::make_unique<CallExpr>(
        unwrap(std::move(callee)),
        std::move(arguments),
        makeRange(lParenToken, rParenToken));
}

std::unique_ptr<Expr> Parser::parseUnary() {
    if (match(Token::Type::Incr)) {
        const auto& opToken = getTokenAndAdvance();
        auto right = parseUnary();
        if (not right) {
            throwParserError(ErrorMsgBuilder::cannot("pump it into the void"));
        }

        if (right->getLValueOpt().has_value()) {
            auto srcRange = makeRange(opToken, *right);
            return std::make_unique<UnaryExpr>(opToken, std::move(right), srcRange);
        }
        else {
            throwParserError(ErrorMsgBuilder::cannot("pump that thing, no grip - no glory"));
        }
    }

    return parseInstance();
}
