
#include "translate.h"

#include "state.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QUrl>
#include <QUrlQuery>

namespace {

// 单次请求长度上限：百度标准版限制 6000 字节，这里按字符保守切块
constexpr int kChunkChars = 1800;

QStringList splitChunks(const QString &text)
{
    QStringList chunks;
    QString current;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        if (!current.isEmpty() && current.size() + line.size() + 1 > kChunkChars) {
            chunks.append(current);
            current.clear();
        }
        if (line.size() > kChunkChars) {
            // 超长单行按字符硬切
            for (int i = 0; i < line.size(); i += kChunkChars)
                chunks.append(line.mid(i, kChunkChars));
            continue;
        }
        if (!current.isEmpty()) current += QLatin1Char('\n');
        current += line;
    }
    if (!current.isEmpty()) chunks.append(current);
    if (chunks.isEmpty()) chunks.append(text);
    return chunks;
}

QString baiduErrorText(const QString &code)
{
    if (code == QLatin1String("52001")) return Translator::tr("请求超时，请重试。");
    if (code == QLatin1String("52003")) return Translator::tr("未授权用户，请检查 appid 是否正确。");
    if (code == QLatin1String("54000")) return Translator::tr("请求参数错误。");
    if (code == QLatin1String("54001"))
        return Translator::tr("签名错误：请确认 appid 与密钥来自「百度翻译开放平台 → 管理控制台 → 我的应用 → 通用翻译」的同一行，且复制完整。");
    if (code == QLatin1String("54003")) return Translator::tr("访问频率受限，请稍后再试。");
    if (code == QLatin1String("54004")) return Translator::tr("账户余额不足。");
    if (code == QLatin1String("58000")) return Translator::tr("客户端 IP 非法。");
    if (code == QLatin1String("58001")) return Translator::tr("译文语言方向不支持。");
    if (code == QLatin1String("58002")) return Translator::tr("服务已关闭。");
    return Translator::tr("翻译失败（错误码 %1）。").arg(code);
}

QString deeplTargetCode(const QString &target)
{
    return target == QLatin1String("zh") ? QStringLiteral("ZH-HANS")
                                         : QStringLiteral("EN-US");
}

} // namespace

Translator::Translator(StateStore *store, QObject *parent)
    : QObject(parent), store_(store)
{
    network_ = new QNetworkAccessManager(this);
}

bool Translator::isConfigured() const
{
    if (!store_) return false;
    if (store_->state.translateProvider == QLatin1String("deepl"))
        return !store_->state.translateDeeplKey.trimmed().isEmpty();
    if (store_->state.translateProvider != QLatin1String("baidu")) return false;
    return !store_->state.translateAppId.trimmed().isEmpty()
        && !store_->state.translateKey.trimmed().isEmpty();
}

QString Translator::missingConfigHint() const
{
    if (store_ && store_->state.translateProvider == QLatin1String("deepl"))
        return tr("尚未配置 DeepL API Key，请在「设置 → 文字工具」中填写。");
    return tr("尚未配置百度翻译的 appid 与密钥，请在「设置 → 文字工具」中填写。");
}

void Translator::translate(const QString &text, const QString &targetLanguage)
{
    if (running_) return;
    if (text.trimmed().isEmpty()) {
        emit failed(tr("没有可翻译的文字。"));
        return;
    }
    if (!isConfigured()) {
        emit failed(missingConfigHint());
        return;
    }

    pending_ = splitChunks(text);
    translated_.clear();
    target_ = (targetLanguage == QLatin1String("zh")) ? QStringLiteral("zh")
                                                     : QStringLiteral("en");
    provider_ = store_->state.translateProvider;
    running_ = true;
    sendNext();
}

void Translator::sendNext()
{
    if (pending_.isEmpty()) {
        running_ = false;
        emit finished(translated_.join(QLatin1Char('\n')));
        return;
    }
    const QString chunk = pending_.takeFirst();
    const bool ok = provider_ == QLatin1String("deepl")
        ? requestDeepl(chunk, target_) : requestBaidu(chunk, target_);
    if (!ok) {
        running_ = false;
        emit failed(tr("无法发起翻译请求。"));
    }
}

void Translator::handleReply()
{
    if (!reply_) return;
    reply_->deleteLater();
    QNetworkReply *reply = reply_;
    reply_ = nullptr;

    const QByteArray body = reply->readAll();
    const QJsonDocument doc = QJsonDocument::fromJson(body);

    if (provider_ == QLatin1String("deepl")) {
        const QJsonObject obj = doc.isObject() ? doc.object() : QJsonObject();
        if (reply->error() != QNetworkReply::NoError || !doc.isObject()) {
            const QString message = obj.value(QStringLiteral("message")).toString().trimmed();
            running_ = false;
            pending_.clear();
            emit failed(message.isEmpty()
                ? tr("DeepL 翻译失败：%1").arg(reply->errorString())
                : tr("DeepL 翻译失败：%1").arg(message));
            return;
        }
        const QJsonArray items = obj.value(QStringLiteral("translations")).toArray();
        QString joined;
        for (int i = 0; i < items.size(); ++i) {
            if (i > 0) joined += QLatin1Char('\n');
            joined += items.at(i).toObject().value(QStringLiteral("text")).toString();
        }
        if (joined.isEmpty()) {
            running_ = false;
            pending_.clear();
            emit failed(tr("DeepL 翻译失败：返回内容为空。"));
            return;
        }
        translated_.append(joined);
        sendNext();
        return;
    }

    if (reply->error() != QNetworkReply::NoError) {
        running_ = false;
        pending_.clear();
        emit failed(reply->errorString());
        return;
    }

    if (!doc.isObject()) {
        running_ = false;
        pending_.clear();
        emit failed(tr("翻译服务返回了无法解析的内容。"));
        return;
    }
    const QJsonObject obj = doc.object();

    if (obj.contains(QStringLiteral("error_code"))) {
        running_ = false;
        pending_.clear();
        emit failed(baiduErrorText(obj.value(QStringLiteral("error_code")).toString()));
        return;
    }
    const QJsonArray items = obj.value(QStringLiteral("trans_result")).toArray();
    QString joined;
    for (int i = 0; i < items.size(); ++i) {
        if (i > 0) joined += QLatin1Char('\n');
        joined += items.at(i).toObject().value(QStringLiteral("dst")).toString();
    }
    if (joined.isEmpty()) {
        running_ = false;
        pending_.clear();
        emit failed(tr("翻译失败：返回内容为空。"));
        return;
    }
    translated_.append(joined);

    sendNext();
}

bool Translator::requestBaidu(const QString &chunk, const QString &target)
{
    const QString appId = store_->state.translateAppId.trimmed();
    const QString key = store_->state.translateKey.trimmed();
    const QString salt = QString::number(QRandomGenerator::global()->bounded(100000, 999999));

    // sign = MD5(appid + q + salt + 密钥)
    const QByteArray raw = (appId + chunk + salt + key).toUtf8();
    const QString sign = QString::fromLatin1(
        QCryptographicHash::hash(raw, QCryptographicHash::Md5).toHex());

    // 手动做百分号编码：空格必须是 %20 而不是 +，否则服务端解码后
    // 与签名所用的原文不一致，会返回 54001 签名错误
    const auto encode = [](const QString &text) {
        return QString::fromLatin1(QUrl::toPercentEncoding(text));
    };
    const QString queryString =
        QStringLiteral("q=%1&from=auto&to=%2&appid=%3&salt=%4&sign=%5")
            .arg(encode(chunk), encode(target), encode(appId), salt, sign);

    QUrl url(QStringLiteral("https://fanyi-api.baidu.com/api/trans/vip/translate"));
    url.setQuery(queryString, QUrl::StrictMode);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/x-www-form-urlencoded"));
    reply_ = network_->get(request);
    connect(reply_, &QNetworkReply::finished, this, &Translator::handleReply);
    return true;
}

bool Translator::requestDeepl(const QString &chunk, const QString &target)
{
    const QString key = store_->state.translateDeeplKey.trimmed();
    const QUrl url(key.endsWith(QLatin1String(":fx"), Qt::CaseInsensitive)
        ? QStringLiteral("https://api-free.deepl.com/v2/translate")
        : QStringLiteral("https://api.deepl.com/v2/translate"));

    QNetworkRequest request(url);
    request.setRawHeader("Authorization",
                         QByteArrayLiteral("DeepL-Auth-Key ") + key.toUtf8());
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/x-www-form-urlencoded"));

    QUrlQuery form;
    form.addQueryItem(QStringLiteral("text"), chunk);
    form.addQueryItem(QStringLiteral("target_lang"), deeplTargetCode(target));
    reply_ = network_->post(request, form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply_, &QNetworkReply::finished, this, &Translator::handleReply);
    return true;
}
