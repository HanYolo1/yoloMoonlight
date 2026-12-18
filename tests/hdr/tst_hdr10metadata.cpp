#include "hdr10metadata.h"

#include <QtTest>

class TestHdr10Metadata : public QObject
{
    Q_OBJECT

private slots:
    void chromaticityUsesTwoHundredThousandthUnits()
    {
        // BT.2020 red and the D65 white point as a host reports them.
        QCOMPARE(Hdr10Metadata::chromaticity(0.708), uint16_t(35400));
        QCOMPARE(Hdr10Metadata::chromaticity(0.292), uint16_t(14600));
        QCOMPARE(Hdr10Metadata::chromaticity(0.3127), uint16_t(15635));
        QCOMPARE(Hdr10Metadata::chromaticity(0.329), uint16_t(16450));
    }

    void chromaticityClampsOutOfRangeValues()
    {
        QCOMPARE(Hdr10Metadata::chromaticity(-0.1), uint16_t(0));
        QCOMPARE(Hdr10Metadata::chromaticity(1.5), uint16_t(50000));
        QCOMPARE(Hdr10Metadata::chromaticity(std::nan("")), uint16_t(0));
    }

    void luminanceRoundsAndSaturates()
    {
        QCOMPARE(Hdr10Metadata::nits(1000.4, 65535), uint32_t(1000));
        QCOMPARE(Hdr10Metadata::nits(1e9, 65535), uint32_t(65535));
        QCOMPARE(Hdr10Metadata::nits(-5, 65535), uint32_t(0));
        QCOMPARE(Hdr10Metadata::tenThousandthNits(0.005), uint32_t(50));
        QCOMPARE(Hdr10Metadata::tenThousandthNits(0.0001), uint32_t(1));
        QCOMPARE(Hdr10Metadata::tenThousandthNits(100), uint32_t(65535));
    }

    void allZeroMetadataIsTreatedAsMissing()
    {
        Hdr10Metadata metadata;
        QVERIFY(!metadata.hasAnyValue());
        metadata.maxContentLightLevel = 800;
        QVERIFY(metadata.hasAnyValue());

        Hdr10Metadata primariesOnly;
        primariesOnly.primaries[2][1] = 2300;
        QVERIFY(primariesOnly.hasAnyValue());
    }

    void equalityComparesEveryField()
    {
        Hdr10Metadata a;
        a.primaries[1][0] = 8500;
        a.maxMasteringLuminance = 1000;
        Hdr10Metadata b = a;
        QVERIFY(a == b);
        b.minMasteringLuminance = 50;
        QVERIFY(a != b);
        b = a;
        b.primaries[1][1] = 1;
        QVERIFY(a != b);
        b = a;
        b.maxFrameAverageLightLevel = 400;
        QVERIFY(a != b);
    }
};

QTEST_APPLESS_MAIN(TestHdr10Metadata)
#include "tst_hdr10metadata.moc"
