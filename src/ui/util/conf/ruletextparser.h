#ifndef RULETEXTPARSER_H
#define RULETEXTPARSER_H

#include <QObject>
#include <QVector>

#include <util/util_types.h>

using RuleCharTypes = quint32;

enum RuleCharType : RuleCharTypes {
    CharNone = 0,
    CharListBegin = (1 << 0), // {
    CharListEnd = (1 << 1), // }
    CharBracketBegin = (1 << 2), // (
    CharBracketEnd = (1 << 3), // )
    CharLetter = (1 << 4), // a-zA-Z
    CharDigit = (1 << 5), // 0-9
    CharValueBegin = (1 << 6), // [
    CharValueEnd = (1 << 7), // ]
    CharValueSeparator = (1 << 8), // ,
    CharColon = (1 << 9), // :
    CharSpace = (1 << 10),
    CharNewLine = (1 << 11), // \n
    CharComment = (1 << 12), // #
    CharNot = (1 << 13), // !
    CharEqualValues = (1 << 14), // =
    CharExtra = (1 << 15), // Name | Value
    CharQuote = (1 << 16), // "
    // Complex types
    CharLineBegin = (CharListBegin | CharListEnd | CharBracketBegin | CharLetter | CharDigit
            | CharValueBegin | CharNot | CharEqualValues),
    CharName = (CharLetter | CharExtra), // a-zA-Z_
    CharValue = (CharDigit | CharExtra), // 0-9._-/\*:
    CharSpaceComment = (CharSpace | CharComment),
    CharLineBreak = (CharSpaceComment | CharNewLine),
};

class RuleFilter
{
public:
    bool isTypeAddress() const;
    bool isTypeList() const;
    bool isEmpty() const;
    bool isDefined() const; // has its values or needs none
    bool hasDefaultValue() const;

    bool hasValues() const { return !values.isEmpty(); }
    void addValue(const QStringView v) { values.append(v); }

public:
    bool isNot : 1 = false;
    bool equalValues : 1 = false;
    bool hasFilterName : 1 = false;
    bool isListEnd : 1 = false;
    bool isLineEnd : 1 = false;
    bool isSectionEnd : 1 = false;

    qint8 type = 0;

    quint16 filterListCount = 0;

    QStringView valuesText; // inside the brackets, as written: with the values' quotes

    StringViewList values; // a quoted value is without its quotes
};

struct RuleTextError
{
    qint8 filterType = 0; // of the wrong filter, FORT_RULE_FILTER_TYPE_INVALID without its name

    int pos = -1; // in the text

    QString message;
};

class RuleTextParser : public QObject
{
    Q_OBJECT

public:
    enum ErrorCode : quint16 {
        ErrorNone = 0,
        ErrorUnexpectedStartOfLine,
        ErrorUnexpectedEndOfList,
        ErrorUnexpectedEndOfValuesList,
        ErrorUnexpectedSymboOfListEnd,
        ErrorUnexpectedEndOfValue,
        ErrorListMaxDepth,
        ErrorExtraFilterName,
        ErrorBadFilterName,
        ErrorNoFilterName,
        ErrorBadSymbol,
    };
    Q_ENUM(ErrorCode)

    explicit RuleTextParser(const QString &text = {}, QObject *parent = nullptr);

    // Resets the parsed state
    void setText(const QString &text);

    ErrorCode errorCode() const { return m_errorCode; }
    const QString &errorMessage() const { return m_error.message; }
    const RuleTextError &error() const { return m_error; }

    bool hasError() const { return errorCode() != ErrorNone; }

    const QVector<RuleFilter> &ruleFilters() const { return m_ruleFilters; }

    bool parse();

    // The position in the text of the filter's value or the other text's part
    int textPos(QStringView v) const { return int(v.data() - m_text.constData()); }

    static QStringList filterNames();

    // The value is written without quotes: of the values' symbols, e.g. "**\ssh.exe", "[::1]"
    static bool isPlainValue(QStringView value);

private:
    void setErrorCode(ErrorCode v) { m_errorCode = v; }

    // At the current symbol by default
    void setError(
            ErrorCode errorCode, const QString &errorMessage, const QChar *errorPtr = nullptr);

    void setupCharPtr();

    bool parseLines();
    bool parseLineComments();
    bool parseLine();
    bool processSectionFilter();
    bool parseLineSection(RuleCharTypes expectedSeparator);
    bool parseSection();
    bool parseSectionBlock();
    bool parseSectionChar();
    void parseSectionList();
    void checkSectionListEnd();
    bool checkListBegin();
    bool checkListEnd();

    bool parseName();
    bool parseNot();
    bool parseEqualValues();

    void parseBracketValues();
    bool parseBracketValue(RuleCharTypes expectedSeparator);
    bool checkBracketValuesSeparator(RuleCharTypes expectedSeparator);
    bool checkBracketValueEnd();
    bool parseValue(bool expectValueEnd);
    bool parseValueChars(bool &expectValueEnd);
    bool checkValueEnd(bool &expectValueEnd);
    bool parseQuotedValue();
    void skipQuotedChars();
    bool checkQuotedValueEnd(QStringView value);
    void setValueEndError();

    bool checkAddFilter();

    void resetFilter();

    void addFilter();
    int beginList(qint8 listType);
    void endList(int filterIndex);

    void resetParsedCharTypes() { m_parsedCharTypes = CharNone; }
    bool hasParsedCharTypes(RuleCharTypes v) { return v == 0 || (m_parsedCharTypes & v) != 0; }

    void ungetChar() { --m_p; }
    void advanceCharPtr() { ++m_p; }

    const QChar *currentCharPtr() const { return m_p; }
    const QChar *parsedCharPtr() const { return m_p - 1; }

    bool isEmpty() const { return m_p >= m_end; }

    RuleFilter &listNode(int filterIndex) { return m_ruleFilters[filterIndex]; }

    bool skipComments(RuleCharTypes expectedCharTypes);

    inline bool parseChars(RuleCharTypes expectedCharTypes, const char *extraChars = nullptr)
    {
        return parseChars(expectedCharTypes, CharNone, extraChars);
    }

    bool parseChars(RuleCharTypes expectedCharTypes, RuleCharTypes skipCharTypes,
            const char *extraChars = nullptr);

    bool nextCharType(RuleCharTypes expectedCharTypes, RuleCharTypes skipCharTypes,
            const char *extraChars = nullptr);

    bool checkNextCharType(RuleCharTypes expectedCharTypes, const QChar c);

    void returnToCharType(RuleCharTypes expectedCharTypes);

private:
    qint8 m_listDepth = 0;
    ErrorCode m_errorCode = ErrorNone;
    RuleCharType m_charType = CharNone;
    RuleCharTypes m_parsedCharTypes = CharNone;
    RuleFilter m_ruleFilter;

    const QChar *m_p = nullptr;
    const QChar *m_end = nullptr;

    QString m_text;
    RuleTextError m_error;

    QVector<RuleFilter> m_ruleFilters;
};

#endif // RULETEXTPARSER_H
