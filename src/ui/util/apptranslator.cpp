#include "apptranslator.h"

namespace {

thread_local int g_sourceTextScopes = 0;

}

QString AppTranslator::translate(
        const char *context, const char *sourceText, const char *disambiguation, int n) const
{
    if (g_sourceTextScopes > 0) {
        return QString::fromUtf8(sourceText);
    }

    return QTranslator::translate(context, sourceText, disambiguation, n);
}

AppTranslator::SourceTextScope::SourceTextScope()
{
    ++g_sourceTextScopes;
}

AppTranslator::SourceTextScope::~SourceTextScope()
{
    --g_sourceTextScopes;
}
