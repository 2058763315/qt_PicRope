#pragma once
// =====================================================================
//  core/translate.h — 在线翻译（百度翻译开放平台）
//  appid 与密钥在「设置 → 文字工具」中配置；长文本按行分块依次请求。
// =====================================================================

#include <QObject>
#include <QString>
#include <QStringList>

class StateStore;
class QNetworkAccessManager;
class QNetworkReply;

class Translator : public QObject
{
    Q_OBJECT
public:
    explicit Translator(StateStore *store, QObject *parent = nullptr);

    bool isConfigured() const;
    QString missingConfigHint() const;   // 未配置密钥时的提示文案

    // targetLanguage：zh / en
    void translate(const QString &text, const QString &targetLanguage);

signals:
    void finished(const QString &text);
    void failed(const QString &message);

private:
    void sendNext();
    void handleReply();
    bool requestBaidu(const QString &chunk, const QString &target);

    StateStore *store_ = nullptr;
    QNetworkAccessManager *network_ = nullptr;
    QNetworkReply *reply_ = nullptr;
    QStringList pending_;
    QStringList translated_;
    QString target_;
    bool running_ = false;
};
