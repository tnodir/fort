#ifndef APPTRANSLATOR_H
#define APPTRANSLATOR_H

#include <QTranslator>

#include <util/classhelpers.h>

// The language's translator, returning the source texts in the thread's SourceTextScope
class AppTranslator : public QTranslator
{
public:
    using QTranslator::QTranslator;

    QString translate(const char *context, const char *sourceText,
            const char *disambiguation = nullptr, int n = -1) const override;

    // For the command line's output, which is in English in any language of the UI
    class SourceTextScope
    {
    public:
        SourceTextScope();
        ~SourceTextScope();
        CLASS_DELETE_COPY_MOVE(SourceTextScope)
    };
};

#endif // APPTRANSLATOR_H
