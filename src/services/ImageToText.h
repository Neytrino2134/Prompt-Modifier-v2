#pragma once
#include <QImage>
#include <QString>
#include <functional>

namespace Services::ImageToText {
// Reads the text on a picture with the default Flash / prompts model from Settings
// (the same model GeminiClient uses for image analysis). The callback receives the
// recognised text, or an error message when `ok` is false.
using Done = std::function<void(bool ok, const QString& textOrError)>;
void recognize(const QString& imagePath, Done done);
// Writes a temporary PNG for the request and removes it when the reply arrives.
void recognize(const QImage& image, Done done);
}
