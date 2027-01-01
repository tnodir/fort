#include "ruletextparser.h"

#include <QHash>

#include <common/fortconf.h>

namespace {

const char *const extraNameChars = "_";
const char *const extraValueChars = "._-/\\*?^";
const char *const extraValueEndChars = "._-/\\*?^:";

int getCharIndex(const char *chars, const char c)
{
    if (c == '\0')
        return -1; // strchr() finds the terminating null character too

    const char *cp = strchr(chars, c);
    return cp ? (cp - chars) : -1;
}

bool isSpaceChar(const QChar c)
{
    // The BOM is at the start of a file's text
    return c.isSpace() || c == QChar::ByteOrderMark;
}

RuleCharType processChar(const QChar c, const char *extraChars = nullptr)
{
    if (c.isLetter()) {
        return CharLetter;
    }

    if (c.isDigit()) {
        return CharDigit;
    }

    if (c == '\n') {
        return CharNewLine;
    }

    if (isSpaceChar(c)) {
        return CharSpace;
    }

    const char c1 = c.toLatin1();

    if (extraChars && getCharIndex(extraChars, c1) >= 0) {
        return CharExtra;
    }

    static const char chars[] = "{}()[],:#!=\"|;\n";
    static const RuleCharType charTypes[] = { CharListBegin, CharListEnd, CharBracketBegin,
        CharBracketEnd, CharValueBegin, CharValueEnd, CharValueSeparator, CharColon, CharComment,
        CharNot, CharEqualValues, CharQuote, CharNewLine, CharNewLine, CharNewLine };

    const int index = getCharIndex(chars, c1);

    return (index >= 0) ? charTypes[index] : CharNone;
}

RuleCharType getCharType(RuleCharType prevCharType, const QChar c, const char *extraChars = nullptr)
{
    if (prevCharType == CharComment) {
        if (c == '\n') {
            return CharNewLine;
        }

        return CharComment;
    }

    return processChar(c, extraChars);
}

const QHash<QString, qint8> &filterTypesMap()
{
    static const QHash<QString, qint8> map = {
        { "ip", FORT_RULE_FILTER_TYPE_ADDRESS },
        { "port", FORT_RULE_FILTER_TYPE_PORT },
        { "local_ip", FORT_RULE_FILTER_TYPE_LOCAL_ADDRESS },
        { "local_port", FORT_RULE_FILTER_TYPE_LOCAL_PORT },
        { "proto", FORT_RULE_FILTER_TYPE_PROTOCOL },
        { "protocol", FORT_RULE_FILTER_TYPE_PROTOCOL },
        { "ip_ver", FORT_RULE_FILTER_TYPE_IP_VERSION },
        { "ip_version", FORT_RULE_FILTER_TYPE_IP_VERSION },
        { "dir", FORT_RULE_FILTER_TYPE_DIRECTION },
        { "direction", FORT_RULE_FILTER_TYPE_DIRECTION },
        { "zones", FORT_RULE_FILTER_TYPE_ZONES },
        { "host", FORT_RULE_FILTER_TYPE_HOST },
        { "area", FORT_RULE_FILTER_TYPE_AREA },
        { "profile", FORT_RULE_FILTER_TYPE_PROFILE },
        { "act", FORT_RULE_FILTER_TYPE_ACTION },
        { "action", FORT_RULE_FILTER_TYPE_ACTION },
        { "opt", FORT_RULE_FILTER_TYPE_OPTION },
        { "option", FORT_RULE_FILTER_TYPE_OPTION },
        { "country", FORT_RULE_FILTER_TYPE_COUNTRY },
        { "path", FORT_RULE_FILTER_TYPE_PATH },
        { "tcp", FORT_RULE_FILTER_TYPE_PORT_TCP },
        { "udp", FORT_RULE_FILTER_TYPE_PORT_UDP },
        { "icmp_type", FORT_RULE_FILTER_TYPE_LOCAL_PORT },
        { "icmp_code", FORT_RULE_FILTER_TYPE_PORT },
    };

    return map;
}

// The value goes on after the closing quote, e.g. "a"b
bool isValueChar(const QChar c)
{
    const RuleCharType charType = processChar(c, extraValueChars);

    return (charType & (CharLetter | CharValue | CharValueBegin | CharQuote)) != 0;
}

}

bool RuleFilter::isTypeAddress() const
{
    return type == FORT_RULE_FILTER_TYPE_ADDRESS || type == FORT_RULE_FILTER_TYPE_ZONES
            || type == FORT_RULE_FILTER_TYPE_AREA || type == FORT_RULE_FILTER_TYPE_HOST
            || type == FORT_RULE_FILTER_TYPE_COUNTRY;
}

bool RuleFilter::isTypeList() const
{
    return type == FORT_RULE_FILTER_TYPE_LIST_AND || type == FORT_RULE_FILTER_TYPE_LIST_OR;
}

bool RuleFilter::isEmpty() const
{
    return !(hasValues() || hasDefaultValue());
}

bool RuleFilter::isDefined() const
{
    return !isEmpty() || equalValues;
}

bool RuleFilter::hasDefaultValue() const
{
    // The type is kept after the previous filter, so the name is required
    return type == FORT_RULE_FILTER_TYPE_ZONES && hasFilterName;
}

RuleTextParser::RuleTextParser(const QString &text, QObject *parent) : QObject(parent)
{
    setText(text);
}

void RuleTextParser::setText(const QString &text)
{
    m_text = text;
    setupCharPtr();

    m_listDepth = 0;
    m_charType = CharNone;
    resetParsedCharTypes();
    setErrorCode(ErrorNone);
    m_error = {};

    m_ruleFilter = {};
    m_ruleFilters.clear();
}

void RuleTextParser::setupCharPtr()
{
    m_p = m_text.data();
    m_end = m_p + m_text.size();
}

bool RuleTextParser::parse()
{
    return parseLines();
}

QStringList RuleTextParser::filterNames()
{
    QStringList names = filterTypesMap().keys();
    names.sort();

    return names;
}

bool RuleTextParser::isPlainValue(QStringView value)
{
    bool expectValueEnd = false;

    for (const QChar c : value) {
        const char *extraChars = expectValueEnd ? extraValueEndChars : extraValueChars;
        const RuleCharType charType = processChar(c, extraChars);

        if ((charType & (CharLetter | CharValue)) != 0)
            continue;

        // e.g. "[::1]"
        if (charType != (expectValueEnd ? CharValueEnd : CharValueBegin))
            return false;

        expectValueEnd = !expectValueEnd;
    }

    return !(value.isEmpty() || expectValueEnd);
}

void RuleTextParser::setError(
        ErrorCode errorCode, const QString &errorMessage, const QChar *errorPtr)
{
    setErrorCode(errorCode);

    m_error = {
        .filterType = m_ruleFilter.type,
        .pos = textPos({ errorPtr ? errorPtr : currentCharPtr(), 0 }),
        .message = errorMessage,
    };
}

bool RuleTextParser::parseLines()
{
    const int filterIndex = beginList(FORT_RULE_FILTER_TYPE_LIST_OR);

    for (;;) {
        if (!parseLineComments())
            break;

        if (!parseLine())
            break;

        if (m_ruleFilter.isListEnd)
            break;
    }

    endList(filterIndex);

    return !hasError();
}

bool RuleTextParser::parseLineComments()
{
    if (!skipComments(CharLineBegin)) {
        if (!isEmpty()) {
            setError(ErrorUnexpectedStartOfLine, tr("Unexpected start of line"));
        }

        return false;
    }

    return true;
}

bool RuleTextParser::parseLine()
{
    const int filterIndex = beginList(FORT_RULE_FILTER_TYPE_LIST_AND);

    RuleCharTypes expectedSeparator = CharNone;

    m_ruleFilter.type = FORT_RULE_FILTER_TYPE_ADDRESS; // Default type

    for (;;) {
        if (!parseLineSection(expectedSeparator))
            break;

        const bool isSectionEnd = m_ruleFilter.isSectionEnd;

        if (!processSectionFilter())
            break;

        // Next default type, if applicable
        if (!isSectionEnd && !m_ruleFilter.hasFilterName) {
            m_ruleFilter.type = m_ruleFilter.isTypeAddress() ? FORT_RULE_FILTER_TYPE_PORT
                                                             : FORT_RULE_FILTER_TYPE_INVALID;
        }

        expectedSeparator = CharColon | CharNewLine;
    }

    endList(filterIndex);

    return !hasError();
}

bool RuleTextParser::processSectionFilter()
{
    if (!checkAddFilter())
        return false;

    const bool isLineEnd = m_ruleFilter.isLineEnd || m_ruleFilter.isListEnd;

    resetFilter();

    return !isLineEnd;
}

bool RuleTextParser::parseLineSection(RuleCharTypes expectedSeparator)
{
    for (;;) {
        if (!nextCharType(CharLineBegin | expectedSeparator, CharSpace)) {
            m_ruleFilter.isLineEnd = true; // End of text or unexpected symbol
            break;
        }

        if (!parseSection())
            break;

        // The line's first filter may have no values too, e.g. "=Local_Port:Act(Block)"
        if (m_ruleFilter.hasFilterName && m_ruleFilter.isDefined()) {
            expectedSeparator |= CharColon;
        }
    }

    return !hasError();
}

bool RuleTextParser::parseSection()
{
    if ((m_charType & (CharListBegin | CharBracketBegin | CharDigit | CharValueBegin)) != 0) {
        return parseSectionBlock();
    }

    return parseSectionChar();
}

bool RuleTextParser::parseSectionBlock()
{
    switch (m_charType) {
    case CharListBegin: {
        parseSectionList();
    } break;
    case CharBracketBegin: {
        parseBracketValues();
    } break;
    case CharDigit:
    case CharValueBegin: {
        const bool expectValueEnd = (m_charType == CharValueBegin);

        parseValue(expectValueEnd);
    } break;
    }

    return false;
}

bool RuleTextParser::parseSectionChar()
{
    switch (m_charType) {
    case CharLetter: {
        return parseName();
    } break;
    case CharNot: {
        return parseNot();
    } break;
    case CharEqualValues: {
        return parseEqualValues();
    } break;
    case CharColon: {
        m_ruleFilter.isSectionEnd = true;
    } break;
    case CharNewLine: {
        m_ruleFilter.isLineEnd = true;
    } break;
    case CharListEnd: {
        m_ruleFilter.isListEnd = true;
        checkListEnd();
    } break;
    }

    return false;
}

void RuleTextParser::parseSectionList()
{
    if (!checkListBegin())
        return;

    if (!parseLines())
        return;

    checkSectionListEnd();
}

void RuleTextParser::checkSectionListEnd()
{
    if (!m_ruleFilter.isListEnd) {
        setError(ErrorUnexpectedEndOfList, tr("Unexpected end of list"));
    }

    m_ruleFilter.isListEnd = false;
}

bool RuleTextParser::checkListBegin()
{
    if (++m_listDepth > FORT_CONF_RULE_FILTER_DEPTH_MAX) {
        setError(ErrorListMaxDepth, tr("Max list depth exceeded: %1").arg(m_listDepth),
                parsedCharPtr());
        return false;
    }

    return true;
}

bool RuleTextParser::checkListEnd()
{
    if (--m_listDepth < 0) {
        setError(ErrorUnexpectedSymboOfListEnd, tr("Unexpected symbol of list end"),
                parsedCharPtr());
        return false;
    }

    return true;
}

bool RuleTextParser::parseName()
{
    const QChar *name = parsedCharPtr();

    if (!parseChars(CharName, extraNameChars)) {
        return false;
    }

    const QStringView nameView(name, currentCharPtr() - name);

    if (m_ruleFilter.hasFilterName) {
        setError(ErrorExtraFilterName, tr("Extra filter name: %1").arg(nameView), name);
        return false;
    }

    const auto nameLower = nameView.toString().toLower();

    m_ruleFilter.type = filterTypesMap().value(nameLower, FORT_RULE_FILTER_TYPE_INVALID);

    if (m_ruleFilter.type == -1) {
        setError(ErrorBadFilterName, tr("Bad filter name: %1").arg(nameView), name);
        return false;
    }

    m_ruleFilter.hasFilterName = true;

    return true;
}

bool RuleTextParser::parseNot()
{
    m_ruleFilter.isNot = !m_ruleFilter.isNot;

    return true;
}

bool RuleTextParser::parseEqualValues()
{
    m_ruleFilter.equalValues = true;

    return true;
}

void RuleTextParser::parseBracketValues()
{
    RuleCharTypes expectedSeparator = CharNone;

    const QChar *text = currentCharPtr();

    for (;;) {
        if (!parseBracketValue(expectedSeparator))
            break;

        expectedSeparator = CharValueSeparator | CharNewLine;
    }

    if (!hasError()) {
        m_ruleFilter.valuesText = QStringView(text, parsedCharPtr() - text);
    }
}

bool RuleTextParser::parseBracketValue(RuleCharTypes expectedSeparator)
{
    resetParsedCharTypes();

    if (!nextCharType(CharValueBegin | CharLetter | CharValue | CharQuote,
                CharLineBreak | CharBracketEnd | expectedSeparator, extraValueEndChars)) {
        checkBracketValueEnd();
        return false;
    }

    if (hasParsedCharTypes(CharBracketEnd)) {
        checkBracketValueEnd();
        return false;
    }

    if (!checkBracketValuesSeparator(expectedSeparator))
        return false;

    if (m_charType == CharQuote) {
        return parseQuotedValue();
    }

    const bool expectValueEnd = hasParsedCharTypes(CharValueBegin);

    return parseValue(expectValueEnd);
}

bool RuleTextParser::checkBracketValuesSeparator(RuleCharTypes expectedSeparator)
{
    if (!hasParsedCharTypes(expectedSeparator)) {
        setError(ErrorUnexpectedEndOfValuesList, tr("Unexpected end of values list"),
                parsedCharPtr());
        return false;
    }

    return true;
}

bool RuleTextParser::checkBracketValueEnd()
{
    if (!hasParsedCharTypes(CharBracketEnd)) {
        setError(ErrorUnexpectedEndOfValuesList, tr("Unexpected end of values list"));
        return false;
    }

    returnToCharType(CharBracketEnd); // Unget new lines

    return true;
}

bool RuleTextParser::parseValue(bool expectValueEnd)
{
    const QChar *value = parsedCharPtr();

    if (!parseValueChars(expectValueEnd))
        return false;

    // A quote within the value, e.g. a"b"
    if (m_charType == CharQuote) {
        setValueEndError();
        return false;
    }

    const QStringView valueView(value, currentCharPtr() - value);

    m_ruleFilter.addValue(valueView);

    return true;
}

bool RuleTextParser::parseValueChars(bool &expectValueEnd)
{
    for (;;) {
        const char *extraChars = expectValueEnd ? extraValueEndChars : extraValueChars;

        if (!parseChars(CharLetter | CharValue, extraChars))
            return false;

        if (!checkValueEnd(expectValueEnd))
            break;
    }

    return !hasError();
}

bool RuleTextParser::checkValueEnd(bool &expectValueEnd)
{
    const bool isValueBegin = (m_charType == CharValueBegin);

    if (isValueBegin || expectValueEnd) {
        if (isValueBegin ? expectValueEnd : (m_charType != CharValueEnd)) {
            setValueEndError();
            return false;
        }

        advanceCharPtr();

        expectValueEnd = isValueBegin;
        return true;
    }

    return false;
}

// The value's text up to the closing quote on its line, taken as is
bool RuleTextParser::parseQuotedValue()
{
    const QChar *value = currentCharPtr();

    skipQuotedChars();

    const QStringView valueView(value, currentCharPtr() - value);

    if (!checkQuotedValueEnd(valueView))
        return false;

    m_ruleFilter.addValue(valueView);

    return true;
}

void RuleTextParser::skipQuotedChars()
{
    while (!isEmpty()) {
        const QChar c = *m_p;

        if (c == '"' || c == '\n')
            break;

        advanceCharPtr();
    }
}

bool RuleTextParser::checkQuotedValueEnd(QStringView value)
{
    const bool isClosed = !isEmpty() && *m_p == '"';

    if (!isClosed || value.isEmpty()) {
        setValueEndError();
        return false;
    }

    advanceCharPtr(); // the closing quote

    if (!isEmpty() && isValueChar(*m_p)) {
        setValueEndError();
        return false;
    }

    return true;
}

void RuleTextParser::setValueEndError()
{
    setError(ErrorUnexpectedEndOfValue, tr("Unexpected end of value"));
}

bool RuleTextParser::checkAddFilter()
{
    if (!m_ruleFilter.isDefined())
        return true;

    if (m_ruleFilter.type == FORT_RULE_FILTER_TYPE_INVALID) {
        setError(ErrorNoFilterName, tr("No filter name"), m_ruleFilter.values.value(0).data());
        return false;
    }

    addFilter();

    return true;
}

void RuleTextParser::resetFilter()
{
    m_ruleFilter.isNot = false;
    m_ruleFilter.equalValues = false;
    m_ruleFilter.hasFilterName = false;
    m_ruleFilter.isLineEnd = false;
    m_ruleFilter.isSectionEnd = false;

    // m_ruleFilter.type is not reset

    m_ruleFilter.valuesText = {};
    m_ruleFilter.values.clear();
}

void RuleTextParser::addFilter()
{
    m_ruleFilters.append(m_ruleFilter);
}

int RuleTextParser::beginList(qint8 listType)
{
    const int nodeIndex = m_ruleFilters.size();

    m_ruleFilter.type = listType;

    addFilter();

    resetFilter();

    return nodeIndex;
}

void RuleTextParser::endList(int filterIndex)
{
    const int currentIndex = m_ruleFilters.size() - 1;

    const int filterListCount = currentIndex - filterIndex;

    if (filterListCount == 0) {
        m_ruleFilters.removeLast(); // Empty list
        return;
    }

    RuleFilter &ruleFilter = m_ruleFilters[filterIndex];

    if (filterListCount == 1) {
        const bool isListNot = ruleFilter.isNot;

        ruleFilter = m_ruleFilters.takeLast(); // List contains only one filter

        // Keep the list's negation
        ruleFilter.isNot = (ruleFilter.isNot != isListNot);
        return;
    }

    ruleFilter.filterListCount = filterListCount;
}

bool RuleTextParser::skipComments(RuleCharTypes expectedCharTypes)
{
    if (!nextCharType(expectedCharTypes, CharLineBreak))
        return false;

    ungetChar();

    return true;
}

bool RuleTextParser::parseChars(
        RuleCharTypes expectedCharTypes, RuleCharTypes skipCharTypes, const char *extraChars)
{
    while (nextCharType(expectedCharTypes, skipCharTypes, extraChars)) {
        continue;
    }

    return !hasError();
}

bool RuleTextParser::nextCharType(
        RuleCharTypes expectedCharTypes, RuleCharTypes skipCharTypes, const char *extraChars)
{
    Q_ASSERT(!extraChars || (expectedCharTypes & CharExtra) != 0);

    expectedCharTypes |= skipCharTypes;

    m_charType = CharNone;

    while (!isEmpty()) {
        const QChar c = *m_p;

        m_charType = getCharType(m_charType, c, extraChars);

        if (!checkNextCharType(expectedCharTypes, c)) {
            return false;
        }

        advanceCharPtr();

        m_parsedCharTypes |= m_charType;

        if ((m_charType & skipCharTypes) == 0)
            return true;
    }

    return false;
}

bool RuleTextParser::checkNextCharType(RuleCharTypes expectedCharTypes, const QChar c)
{
    if (m_charType == CharNone) {
        setError(ErrorBadSymbol, tr("Bad symbol: %1").arg(c));
        return false;
    }

    if ((m_charType & expectedCharTypes) == 0) {
        return false;
    }

    return true;
}

void RuleTextParser::returnToCharType(RuleCharTypes expectedCharTypes)
{
    for (;;) {
        const QChar c = *(m_p - 1);

        m_charType = getCharType(CharNone, c);

        if ((m_charType & expectedCharTypes) != 0)
            break;

        ungetChar();
    }
}
