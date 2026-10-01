#pragma once

#include <vector>
#include <string>
#include <QImage>
#include <QClipboard>

namespace Services {

struct ClipboardItem {
    enum class Type {
        FilePath,
        ImageData
    };

    Type type = Type::FilePath;
    std::string filePath;
    QImage image;
};

class ClipboardService {
public:
    ClipboardService();

    bool hasImageContent() const;
    std::vector<ClipboardItem> extractClipboardItems() const;

private:
    std::vector<std::string> getFileUrls() const;
};

} // namespace Services
