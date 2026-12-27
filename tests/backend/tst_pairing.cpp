// Pairs with a simulated host on the loopback interface. The host chooses most of the
// data that pairing reads, so broken answers must fail cleanly.
#include <QtTest>
#include <QCryptographicHash>
#include <QReadWriteLock>
#include <QRunnable>
#include <QSettings>
#include <QTcpSocket>
#include <QThread>
#include <QUrlQuery>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#define private public // NvComputer can otherwise only be made from a host's answer
#include "backend/nvcomputer.h"
#undef private
#include "backend/nvpairingmanager.h"
#include "../power/tlsfixture.h"

extern "C" const char* LiGetLaunchUrlQueryParameters(void) { return ""; }

static const QByteArray kPin("1234");

static QByteArray aes(const QByteArray& data, const QByteArray& key, bool encrypt)
{
    QByteArray out(data.size(), 0);
    int length = 0;
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    EVP_CipherInit(ctx, EVP_aes_128_ecb(), (const unsigned char*)key.constData(), nullptr, encrypt);
    EVP_CIPHER_CTX_set_padding(ctx, 0);
    EVP_CipherUpdate(ctx, (unsigned char*)out.data(), &length, (const unsigned char*)data.constData(), data.size());
    EVP_CIPHER_CTX_free(ctx);
    return out;
}

class FakeHost : public QTcpServer
{
public:
    TlsCredentials credentials;
    QByteArray certificate; // What the host claims to be its certificate
    QCryptographicHash::Algorithm hash = QCryptographicHash::Sha256;
    int extraChallengeBytes = 0;
    bool paddingIsZero = false;

    explicit FakeHost(const TlsCredentials& value) : credentials(value), certificate(value.certificate.toPem())
    {
        if (!listen(QHostAddress::LocalHost, 0)) qFatal("Loopback test listen failed");
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket* socket = nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                if (!socket->canReadLine()) return;
                const QByteArray line = socket->readLine();
                socket->readAll();
                const QByteArray body = answer(QUrl(QString::fromLatin1(line.split(' ').value(1))));
                socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " +
                              QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
    }

private:
    QByteArray m_Key;
    const QByteArray m_Secret = QByteArray(16, 's');

    QByteArray signature() const
    {
        const QByteArray der = credentials.certificate.toDer();
        const unsigned char* data = (const unsigned char*)der.constData();
        X509* cert = d2i_X509(nullptr, &data, der.size());
        const ASN1_BIT_STRING* bits;
        X509_get0_signature(&bits, nullptr, cert);
        const QByteArray result((const char*)ASN1_STRING_get0_data(bits), ASN1_STRING_length(bits));
        X509_free(cert);
        return result;
    }

    QByteArray sign(const QByteArray& data) const
    {
        const QByteArray pem = credentials.key.toPem();
        BIO* bio = BIO_new_mem_buf(pem.constData(), pem.size());
        EVP_PKEY* key = PEM_read_bio_PrivateKey(bio, nullptr, nullptr, nullptr);
        BIO_free(bio);
        EVP_MD_CTX* ctx = EVP_MD_CTX_new();
        size_t length = 1024;
        QByteArray out((int)length, 0);
        EVP_DigestSignInit(ctx, nullptr, EVP_sha256(), nullptr, key);
        EVP_DigestSign(ctx, (unsigned char*)out.data(), &length, (const unsigned char*)data.constData(), data.size());
        EVP_MD_CTX_free(ctx);
        EVP_PKEY_free(key);
        return out.left((int)length);
    }

    QByteArray answer(const QUrl& url)
    {
        const QUrlQuery query(url);
        const auto hex = [&](const char* name) { return QByteArray::fromHex(query.queryItemValue(name).toLatin1()); };
        QByteArray extra;
        if (query.queryItemValue("phrase") == "getservercert") {
            m_Key = QCryptographicHash::hash(hex("salt") + kPin, hash).left(16);
            extra = "<plaincert>" + certificate.toHex() + "</plaincert>";
        }
        else if (query.hasQueryItem("clientchallenge")) {
            const QByteArray challenge = aes(hex("clientchallenge"), m_Key, false);
            QByteArray response = QCryptographicHash::hash(challenge + signature() + m_Secret, hash) + QByteArray(16, 'c');
            response.append(QByteArray(48 - response.size(), 0));
            extra = "<challengeresponse>" + (aes(response, m_Key, true) + QByteArray(extraChallengeBytes, 'x')).toHex() + "</challengeresponse>";
        }
        else if (query.hasQueryItem("serverchallengeresp")) {
            const QByteArray response = aes(hex("serverchallengeresp"), m_Key, false);
            const int length = QCryptographicHash::hashLength(hash);
            paddingIsZero = response.size() == 32 && response.mid(length) == QByteArray(32 - length, 0);
            extra = "<pairingsecret>" + (m_Secret + sign(m_Secret)).toHex() + "</pairingsecret>";
        }
        return "<root status_code=\"200\"><paired>1</paired>" + extra + "</root>";
    }
};

class PairingTest : public QObject
{
    Q_OBJECT
    QTemporaryDir directory;
    TlsCredentials credentials;

    NvPairingManager::PairState pair(FakeHost& host, const QString& version, QSslCertificate& result)
    {
        TlsServer https(credentials);
        https.results = {{"<root status_code=\"200\"><paired>1</paired></root>"}};
        NvComputer computer;
        computer.activeAddress = NvAddress("127.0.0.1", host.serverPort());
        computer.activeHttpsPort = https.serverPort();
        computer.isNvidiaServerSoftware = false;
        return NvPairingManager(&computer).pair(version, kPin, result);
    }

private slots:
    void initTestCase()
    {
        QVERIFY(directory.isValid());
        QCoreApplication::setOrganizationName("MoonlightPairingTest");
        QCoreApplication::setApplicationName("Isolated");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
        credentials = TlsCredentials::generate(directory.path(), "host");
    }

    void pairs()
    {
        for (const bool modern : {true, false}) {
            FakeHost host(credentials);
            host.hash = modern ? QCryptographicHash::Sha256 : QCryptographicHash::Sha1;
            QSslCertificate result;
            QCOMPARE(pair(host, modern ? "7.1.431.0" : "4.0.0.0", result), NvPairingManager::PAIRED);
            QCOMPARE(result, credentials.certificate);
            QVERIFY(host.paddingIsZero);
        }
    }

    void certificateThatOnlyQtCanRead()
    {
        FakeHost host(credentials);
        host.certificate.prepend('\0');
        QVERIFY(!QSslCertificate(host.certificate).isNull());
        QSslCertificate result;
        QCOMPARE(pair(host, "7.1.431.0", result), NvPairingManager::FAILED);
        QVERIFY(result.isNull());
    }

    void incompleteCipherBlock()
    {
        FakeHost host(credentials);
        host.extraChallengeBytes = 1;
        QSslCertificate result;
        QCOMPARE(pair(host, "7.1.431.0", result), NvPairingManager::FAILED);
        QVERIFY(result.isNull());
    }
};

QTEST_MAIN(PairingTest)
#include "tst_pairing.moc"
