#include <QtTest>
#include <QSqlField>
#include "core/MacroExpander.h"

class MacroExpanderTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void existingCWMacros();
    void spotComment();
    void missingValues();
    void literalText();
    void savedQSO();
    void spotCommentIsSingleLine();
    void currentAndSavedQSOStaySeparate();
    void commentAndMyNote();
    void missingCommentAndMyNote();
    void myStateFromCounty();
};

void MacroExpanderTest::initTestCase()
{
    QLoggingCategory::setFilterRules("*.debug=false");
}

void MacroExpanderTest::existingCWMacros()
{
    const MacroExpander::Context context = {
        {"callsign", "dl1abc"}, {"name_intl", "Hans"}, {"rst_sent", "599"},
        {"greeting", "gm"}, {"qth_intl", "Munich"}, {"station_callsign", "ok1abc"},
        {"my_name_intl", "Petr"}, {"my_city_intl", "Praha"}, {"my_gridsquare", "jo70aa"},
        {"my_sig_intl", "pota"}, {"my_sig_info_intl", "cz-0001"}, {"my_iota", "eu-001"},
        {"my_sota_ref", "ok/st-001"}, {"my_wwff_ref", "okff-0001"},
        {"state", "on"}, {"my_pota_ref", "ca-0001"},
        {"my_vucc_grids", "jo70,jo80"}, {"tx_pwr", "0.5"}, {"stx_string", "test"}, {"stx", "9"}
    };
    const auto result = MacroExpander::expand(
        "<DXCALL>|<NAME>|<RST>|<RSTN>|<GREETING>|<QTH>|<MYCALL>|<MYNAME>|<MYQTH>|"
        "<MYLOCATOR>|<MYGRID>|<MYSIG>|<MYSIGINFO>|<MYIOTA>|<MYSOTA>|<MYWWFT>|<MYVUCC>|"
        "<MYPWR>|<EXCHSTR>|<EXCHNR>|<EXCHNRN>|<DXSTATE>|<MYPOTA>", context);
    QCOMPARE(result.text, QString("DL1ABC|HANS|599|5NN|GM|Munich|OK1ABC|PETR|PRAHA|"
                                  "JO70AA|JO70AA|POTA|CZ-0001|EU-001|OK/ST-001|OKFF-0001|"
                                  "JO70,JO80|0.5|TEST|009|TTN|ON|CA-0001"));
    QVERIFY(result.missingMacros.isEmpty());
    QCOMPARE(MacroExpander::expand("<EXCHNR> <EXCHNRN>", MacroExpander::Context()).text,
             QString("000 TTT"));
}

void MacroExpanderTest::spotComment()
{
    const MacroExpander::Context context = {
        {"gridsquare", "jn58td"}, {"prop_mode", "es"}, {"my_gridsquare", "jo70aa"},
        {"mode", "SSB"}, {"rst_sent", "59"}
    };
    const auto result = MacroExpander::expand("<DXLOCATOR><PROP><MYLOCATOR> <MODE> <RST>", context);
    QCOMPARE(result.text, QString("JN58TD<ES>JO70AA SSB 59"));
    QVERIFY(result.missingMacros.isEmpty());
    QCOMPARE(MacroExpander::expand("<DXGRID> <PROPMODE>", context).text, QString("JN58TD ES"));
    QCOMPARE(MacroExpander::expand("<<PROPMODE>>", context).text, QString("<ES>"));
    QVERIFY(MacroExpander::helpText().contains("<PROP>"));
    QVERIFY(MacroExpander::helpText().contains("<DXLOCATOR>"));
}

void MacroExpanderTest::missingValues()
{
    const auto result = MacroExpander::expand("<DXLOCATOR><PROP><MYLOCATOR> <PROP>",
                                             {{"my_gridsquare", "JO70AA"}});
    QCOMPARE(result.text, QString("JO70AA "));
    QCOMPARE(result.missingMacros, QStringList({"<DXLOCATOR>", "<PROP>"}));
    QVERIFY(MacroExpander::expand("", MacroExpander::Context()).missingMacros.isEmpty());
}

void MacroExpanderTest::literalText()
{
    const auto result = MacroExpander::expand("Thanks <NAME> <ES> <+> <++> <-> <--> <UNKNOWN>",
                                             {{"name_intl", "<MYCALL>"}, {"station_callsign", "OK1ABC"}});
    QCOMPARE(result.text, QString("Thanks <MYCALL> <ES> <+> <++> <-> <--> <UNKNOWN>"));
    QVERIFY(result.missingMacros.isEmpty());
}

void MacroExpanderTest::savedQSO()
{
    QSqlRecord qso;
    const QStringList fields = {"gridsquare", "my_gridsquare", "prop_mode", "mode", "rst_sent",
                                "name_intl", "name", "tx_pwr", "comment_intl", "comment", "notes_intl", "notes"};
    const QStringList values = {"JN58TD", "JO70AA", "ES", "SSB", "59", "", "Hans", "0.5",
                                "", "Good signal", "", "Try tomorrow"};
    for ( int i = 0; i < fields.size(); ++i )
    {
        QSqlField field;
        field.setName(fields[i]);
        field.setValue(values[i]);
        qso.append(field);
    }
    const auto context = MacroExpander::fromQSO(qso);
    QCOMPARE(MacroExpander::expand("<DXLOCATOR><PROP><MYLOCATOR> <MODE> <RST> <NAME> <MYPWR>", context).text,
             QString("JN58TD<ES>JO70AA SSB 59 HANS 0.5"));
    QVERIFY(MacroExpander::expand("<GREETING>", context).missingMacros.contains("<GREETING>"));
    QCOMPARE(MacroExpander::expand("<COMMENT>|<MYNOTES>", context).text,
             QString("Good signal|Try tomorrow"));
    qso.setValue("comment_intl", QString::fromUtf8("Pěkný signál"));
    qso.setValue("notes_intl", QString::fromUtf8("Zkusit zítra"));
    QCOMPARE(MacroExpander::expand("<COMMENT>|<MYNOTES>", MacroExpander::fromQSO(qso)).text,
             QString::fromUtf8("Pěkný signál|Zkusit zítra"));
    qso.setValue("name_intl", "Petr");
    qso.setValue("tx_pwr", 1.9);
    QCOMPARE(MacroExpander::expand("<NAME> <MYPWR>", MacroExpander::fromQSO(qso)).text,
             QString("PETR 2"));
    qso.setValue("tx_pwr", 0);
    const auto zeroPower = MacroExpander::expand("<MYPWR>", MacroExpander::fromQSO(qso));
    QCOMPARE(zeroPower.text, QString("0"));
    QVERIFY(zeroPower.missingMacros.isEmpty());
}

void MacroExpanderTest::spotCommentIsSingleLine()
{
    const auto result = MacroExpander::expandSpotComment("  <QTH> <MODE>\r\n  ",
                                                        {{"qth_intl", "Prague\r\nsh/dx"}, {"mode", "ssb"}});
    QCOMPARE(result.text, QString("Prague  sh/dx SSB"));
    QVERIFY(result.missingMacros.isEmpty());
    QCOMPARE(MacroExpander::expand("<QTH>", {{"qth_intl", "Prague\n"}}).text, QString("Prague\n"));
    QCOMPARE(MacroExpander::expandSpotComment("<PROP>", {}).missingMacros, QStringList({"<PROP>"}));
}

void MacroExpanderTest::currentAndSavedQSOStaySeparate()
{
    QSqlRecord saved;
    const QStringList fields = {"callsign", "gridsquare", "my_gridsquare", "mode", "prop_mode", "rst_sent",
                                "comment_intl", "notes_intl"};
    const QStringList values = {"DL1ABC", "JN58TD", "JO70AA", "SSB", "ES", "59", "Saved comment", "Saved note"};
    for ( int i = 0; i < fields.size(); ++i )
    {
        QSqlField field;
        field.setName(fields[i]);
        field.setValue(values[i]);
        saved.append(field);
    }
    const MacroExpander::Context current = {
        {"callsign", "OK2XYZ"}, {"gridsquare", "JN89AA"}, {"my_gridsquare", "JN79AA"},
        {"mode", "CW"}, {"prop_mode", "TR"}, {"rst_sent", "599"},
        {"comment_intl", "Current comment"}, {"notes_intl", "Current note"}
    };
    const QString text = "<DXCALL> <DXLOCATOR><PROP><MYLOCATOR> <MODE> <RST> <COMMENT>|<MYNOTES>";
    QCOMPARE(MacroExpander::expandSpotComment(text, current).text,
             QString("OK2XYZ JN89AA<TR>JN79AA CW 599 Current comment|Current note"));
    QCOMPARE(MacroExpander::expandSpotComment(text, MacroExpander::fromQSO(saved)).text,
             QString("DL1ABC JN58TD<ES>JO70AA SSB 59 Saved comment|Saved note"));
    QCOMPARE(saved.value("callsign").toString(), QString("DL1ABC"));
}

void MacroExpanderTest::commentAndMyNote()
{
    const MacroExpander::Context context = {
        {"comment_intl", "Good\nsignal <DXCALL>"}, {"notes_intl", "Try tomorrow\r\nAfter 08:00"}
    };
    const MacroExpander::Result result = MacroExpander::expand("<COMMENT>|<MYNOTES> <UNKNOWN_NAME>", context);
    QCOMPARE(result.text, QString("Good signal <DXCALL>|Try tomorrow  After 08:00 <UNKNOWN_NAME>"));
    QVERIFY(result.missingMacros.isEmpty());
    QCOMPARE(MacroExpander::expandSpotComment("<COMMENT>|<MYNOTES>", context).text,
             QString("Good signal <DXCALL>|Try tomorrow  After 08:00"));
    QCOMPARE(context.value("notes_intl"), QString("Try tomorrow\r\nAfter 08:00"));
    QVERIFY(MacroExpander::helpText().contains("<COMMENT>"));
    QVERIFY(MacroExpander::helpText().contains("<MYNOTES>"));
}

void MacroExpanderTest::missingCommentAndMyNote()
{
    const MacroExpander::Result result = MacroExpander::expandSpotComment("<COMMENT><MYNOTES><MYNOTES>", {});
    QVERIFY(result.text.isEmpty());
    QCOMPARE(result.missingMacros, QStringList({"<COMMENT>", "<MYNOTES>"}));
}

void MacroExpanderTest::myStateFromCounty()
{
    QCOMPARE(MacroExpander::stateFromCounty("TX,Travis", 291), QString("TX"));
    QCOMPARE(MacroExpander::stateFromCounty("AK,Anchorage", 6), QString("AK"));
    QCOMPARE(MacroExpander::stateFromCounty("Travis", 291), QString());
    QCOMPARE(MacroExpander::stateFromCounty("AB-01", 15), QString());
    QCOMPARE(MacroExpander::stateFromCounty("TX,Travis", 1), QString());

    QSqlRecord qso;
    const QStringList fields = {"my_state", "my_cnty", "my_dxcc"};
    for ( const QString &name : fields )
    {
        QSqlField field;
        field.setName(name);
        qso.append(field);
    }
    qso.setValue("my_cnty", "tx,Travis");
    qso.setValue("my_dxcc", 291);
    QCOMPARE(MacroExpander::expand("<MYSTATE>", MacroExpander::fromQSO(qso)).text, QString("TX"));
    qso.setValue("my_state", "ON");
    qso.setValue("my_dxcc", 1);
    QCOMPARE(MacroExpander::expand("<MYSTATE>", MacroExpander::fromQSO(qso)).text, QString("ON"));
    QVERIFY(MacroExpander::helpText().contains("<MYSTATE>"));
}

QTEST_APPLESS_MAIN(MacroExpanderTest)
#include "tst_macroexpander.moc"
