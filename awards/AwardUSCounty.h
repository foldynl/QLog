#ifndef QLOG_AWARDS_AWARDUSCOUNTY_H
#define QLOG_AWARDS_AWARDUSCOUNTY_H

#include "SecondarySubdivisionAward.h"

class AwardUSCounty : public SecondarySubdivisionAward
{
public:
    AwardUSCounty();
    QString displayName() const override;

protected:
    // County names repeat across states. The full CNTY code includes the state.
    QString totalKeyColumn() const override { return QStringLiteral("col2"); }
};

#endif // QLOG_AWARDS_AWARDUSCOUNTY_H
