#ifndef ZONESOURCEWRAPPER_H
#define ZONESOURCEWRAPPER_H

#include <util/json/mapwrapper.h>

class ZoneSourceWrapper : public MapWrapper
{
public:
    enum SourceId {
        SourceText = 0,
        SourceFile,
        SourceJsonFile,
        SourceHostsText,
        SourceHostsFile,
        SourceDomainsFile,
        SourceDomainsHostsFile,
        SourceWinSpyBlock,
        SourceFireHol_Level1,
        SourceTasix,
        SourceNetApiAttackers,
        SourceGitHubMeta,
        SourceAwsIpRanges,
        SourceOisdBig,
        SourceStevenBlackHosts,
        SourceHaGeZiMicrosoft,
        SourceOisdNsfwSmall,
        SourceSinfoniettaGambling,
    };

    explicit ZoneSourceWrapper(const QVariant &var = {});

    int id() const;
    void setId(int id);

    QString code() const;
    QString title() const;
    QString zoneType() const;
    bool subdomains() const;
    QString url() const;
    QString formData() const;
    QString jsonFilter() const;

    bool isTextInline() const;

    static int idByCode(const QString &code);
};

#endif // ZONESOURCEWRAPPER_H
