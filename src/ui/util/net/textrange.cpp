#include "textrange.h"

TextRange::TextRange(QObject *parent) : ValueRange(parent) { }

int TextRange::sizeToWrite() const
{
    return sizeof(quint16);
}

bool TextRange::fromList(const StringViewList &list, bool /*sort*/)
{
    clear();

    return parseLines(list, [&](const QStringView line) {
        return parseText(line.toString().toUpper()) == ErrorOk;
    });
}
