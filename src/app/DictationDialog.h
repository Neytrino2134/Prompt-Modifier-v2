#pragma once
#include "DialogChrome.h"
#include "SpeechModelChoices.h"
#include "services/MicrophoneRecorder.h"
#include "services/SpeechTranscription.h"
#include "services/ModelCatalog.h"
#include "services/GeminiClient.h"
#include <QComboBox>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QTimer>
#include <QElapsedTimer>
namespace UI {
class DictationDialog final:public QDialog {
    Services::MicrophoneRecorder recorder;QTimer poll,limit;QElapsedTimer elapsed;QNetworkAccessManager network;
    QComboBox* model;QLabel* status;QPushButton *record,*use;QPlainTextEdit* preview;
public:
    explicit DictationDialog(QWidget* parent=nullptr):QDialog(parent),network(this) {
        setObjectName("DictationDialog");setWindowTitle("Диктовка • Text Input");setStyleSheet(Design::content());resize(560,440);
        auto* root=new QVBoxLayout(this);root->setContentsMargins(16,12,16,12);root->setSpacing(12);
        model=new QComboBox(this);model->setObjectName("dictationModel");populateSpeechModels(model);model->setMinimumHeight(40);root->addWidget(model);
        status=new QLabel("Микрофон по умолчанию Windows • запись до 120 секунд",this);status->setWordWrap(true);root->addWidget(status);
        record=new QPushButton("Начать запись",this);record->setObjectName("dictationRecord");record->setMinimumHeight(44);root->addWidget(record);
        preview=new QPlainTextEdit(this);preview->setObjectName("dictationPreview");preview->setPlaceholderText("Распознанный текст можно исправить перед вставкой");root->addWidget(preview,1);
        use=new QPushButton("Добавить текст в ноду",this);use->setObjectName("dictationInsert");use->setEnabled(false);use->setMinimumHeight(40);use->setProperty("role","primary");root->addWidget(use);
        auto* cancel=new QPushButton("Отмена",this);cancel->setMinimumHeight(40);root->addWidget(cancel);connect(cancel,&QPushButton::clicked,this,&QDialog::reject);connect(use,&QPushButton::clicked,this,&QDialog::accept);
        connect(preview,&QPlainTextEdit::textChanged,this,[this]{use->setEnabled(!preview->toPlainText().trimmed().isEmpty() && record->isEnabled() && !recorder.active());});
        poll.setInterval(50);connect(&poll,&QTimer::timeout,this,[this]{recorder.collect();status->setText(QString("Запись: %1 с • нажмите остановить для распознавания").arg(elapsed.elapsed()/1000));});
        limit.setSingleShot(true);limit.setInterval(120000);connect(&limit,&QTimer::timeout,record,&QPushButton::click);
        connect(record,&QPushButton::clicked,this,[this]{
            if(!recorder.active()) {
                if(apiKey().isEmpty()){status->setText(Services::Speech::isOpenAI(model->currentData().toString())?"Добавьте ключ OpenAI в настройках приложения.":"Добавьте ключ Gemini в настройках приложения.");return;}
                if(!recorder.start()){status->setText("Не удалось открыть микрофон. Проверьте устройство и доступ в настройках Windows.");return;}
                use->setEnabled(false);model->setEnabled(false);record->setText("Остановить и распознать");elapsed.start();poll.start();limit.start();return;
            }
            poll.stop();limit.stop();const auto pcm=recorder.stop();record->setEnabled(false);status->setText("Распознавание речи…");
            if(pcm.size()<3200){status->setText("Запись слишком короткая. Повторите запись.");reset();return;}
            auto* reply=Services::Speech::post(network,apiKey(),model->currentData().toString(),Services::Speech::wav(pcm));
            connect(reply,&QNetworkReply::finished,this,[this,reply]{const auto response=QJsonDocument::fromJson(reply->readAll()).object();const auto text=Services::Speech::text(response);if(reply->error()!=QNetworkReply::NoError)status->setText(QString("Ошибка распознавания (HTTP %1). Проверьте ключ, доступ к модели и соединение.").arg(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()));else if(text.isEmpty())status->setText("Речь не распознана. Повторите запись или выберите другую модель.");else{preview->setPlainText(text);status->setText("Текст готов. Проверьте его и добавьте в ноду.");}reply->deleteLater();reset();});
        });
        installDialogChrome(this,root);
        for(auto* button:findChildren<QPushButton*>()){button->setCursor(Qt::PointingHandCursor);button->setAutoDefault(false);}
    }
    ~DictationDialog() override {poll.stop();limit.stop();recorder.stop();}
    QString transcript() const {return preview->toPlainText().trimmed();}
private:
    QString apiKey() const {
        if(!Services::Speech::isOpenAI(model->currentData().toString()))return Services::GeminiClient::instance().getApiKey().trimmed();
        const auto saved=QSettings("PromptModifier2","PromptModifierApp").value("openai_api_key").toString().trimmed();
        return saved.isEmpty()?qEnvironmentVariable("OPENAI_API_KEY").trimmed():saved;
    }
    void reset(){record->setEnabled(true);record->setText("Начать запись");model->setEnabled(true);use->setEnabled(!transcript().isEmpty());}
};
}
