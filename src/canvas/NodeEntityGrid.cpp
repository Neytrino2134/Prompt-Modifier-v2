#include "NodeEntity.h"
#include <algorithm>
#include <cmath>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QVariant>

namespace Canvas {

std::string NodeEntity::getImageInputSetting(const std::string &key, const std::string &fallback) const {
    if (getImageInputMode() == 4 && isIndividualGridSettings() && m_selectedBatchIndex >= 0 &&
        m_selectedBatchIndex < int(m_batchFiles.size())) {
        const auto map =
            QJsonDocument::fromJson(QByteArray::fromStdString(getProperty("batch_file_settings", "{}")))
                .object();
        const auto value = map[QString::fromStdString(m_batchFiles[m_selectedBatchIndex])]
                               .toObject()[QString::fromStdString(key)];
        if (!value.isUndefined() && !value.isNull())
            return value.toVariant().toString().toStdString();
    }
    return getProperty(key, fallback);
}

void NodeEntity::setImageInputSetting(const std::string &key, const std::string &value) {
    if (getImageInputMode() == 4 && isIndividualGridSettings() && m_selectedBatchIndex >= 0 &&
        m_selectedBatchIndex < int(m_batchFiles.size())) {
        auto map =
            QJsonDocument::fromJson(QByteArray::fromStdString(getProperty("batch_file_settings", "{}")))
                .object();
        const auto path = QString::fromStdString(m_batchFiles[m_selectedBatchIndex]);
        auto settings = map[path].toObject();
        settings[QString::fromStdString(key)] = QString::fromStdString(value);
        map[path] = settings;
        setProperty("batch_file_settings", QJsonDocument(map).toJson(QJsonDocument::Compact).toStdString());
    } else
        setProperty(key, value);
}

void NodeEntity::applyCurrentGridToAll() {
    QJsonObject settings;
    for (const auto *key : {"grid_rows", "grid_cols", "crop_x", "crop_y", "crop_w", "crop_h",
                            "border_thickness_enabled", "grid_border_width", "grid_border_mode",
                            "custom_dividers_enabled", "grid_col_dividers", "grid_row_dividers"}) {
        const auto value = getImageInputSetting(key, getProperty(key));
        if (!value.empty())
            settings[key] = QString::fromStdString(value);
    }
    QJsonObject map;
    for (const auto &path : m_batchFiles)
        map[QString::fromStdString(path)] = settings;
    for (auto i = settings.begin(); i != settings.end(); ++i)
        setProperty(i.key().toStdString(), i.value().toString().toStdString());
    setProperty("batch_file_settings", QJsonDocument(map).toJson(QJsonDocument::Compact).toStdString());
    markDirty();
}

void NodeEntity::resetGridForCurrent() {
    setCropBounds(0, 0, 1, 1);
    setGridRows(2);
    setGridCols(2);
    setBorderThicknessEnabled(false);
    setCustomDividersEnabled(false);
    setImageInputSetting("grid_col_dividers","[]");
    setImageInputSetting("grid_row_dividers","[]");
    markDirty();
}

void NodeEntity::resetGridForAll() {
    setProperty("batch_file_settings", "{}");
    for (const auto &[key, value] :
         std::vector<std::pair<std::string, std::string>>{{"grid_rows", "2"},
                                                          {"grid_cols", "2"},
                                                          {"crop_x", "0"},
                                                          {"crop_y", "0"},
                                                          {"crop_w", "1"},
                                                          {"crop_h", "1"},
                                                          {"border_thickness_enabled", "0"},
                                                          {"custom_dividers_enabled", "0"}})
        setProperty(key, value);
    markDirty();
}

std::vector<std::pair<QRectF, QString>> NodeEntity::computeGridSliceRects() const {
    std::vector<std::pair<QRectF, QString>> result;
    int rows = getGridRows();
    int cols = getGridCols();
    float bx = getCropX();
    float by = getCropY();
    float bw = getCropW();
    float bh = getCropH();

    auto divisions = [&](int count, const char *key) {
        std::vector<double> points{0.0};
        if (isCustomDividersEnabled()) {
            const auto array =
                QJsonDocument::fromJson(QByteArray::fromStdString(getImageInputSetting(key, "[]"))).array();
            if (array.size() == count - 1)
                for (const auto &v : array) {
                    const auto n = v.toDouble(-1);
                    if (std::isfinite(n) && n > 0 && n < 1)
                        points.push_back(n);
                }
        }
        if (points.size() != size_t(count)) {
            points = {0};
            for (int i = 1; i < count; ++i)
                points.push_back(double(i) / count);
        }
        std::sort(points.begin(), points.end());
        if (std::adjacent_find(points.begin(), points.end()) != points.end()) {
            points = {0};
            for (int i = 1; i < count; ++i)
                points.push_back(double(i) / count);
        }
        points.push_back(1.0);
        return points;
    };
    const auto xs = divisions(cols, "grid_col_dividers"), ys = divisions(rows, "grid_row_dividers");
    const auto selected = getSelectedGridCells();
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            int cellIdx = r * cols + c;
            if (!selected.empty() && std::find(selected.begin(), selected.end(), cellIdx) == selected.end()) {
                continue;
            }
            result.push_back(
                {QRectF(bx + xs[c] * bw, by + ys[r] * bh, (xs[c + 1] - xs[c]) * bw, (ys[r + 1] - ys[r]) * bh),
                 QString("r%1c%2").arg(r + 1).arg(c + 1)});
        }
    return result;
}

std::vector<int> NodeEntity::getSelectedGridCells() const {
    std::vector<int> cells;
    std::string jsonStr = getImageInputSetting("grid_selected_cells", "[]");
    auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr));
    if (doc.isArray()) {
        for (const auto &v : doc.array()) {
            if (v.isDouble())
                cells.push_back(v.toInt());
        }
    }
    return cells;
}

void NodeEntity::setSelectedGridCells(const std::vector<int> &cells) {
    QJsonArray arr;
    for (int c : cells)
        arr.append(c);
    setImageInputSetting("grid_selected_cells",
                         QJsonDocument(arr).toJson(QJsonDocument::Compact).toStdString());
    markDirty();
}

bool NodeEntity::isGridCellSelected(int cellIndex) const {
    auto cells = getSelectedGridCells();
    if (cells.empty())
        return true;
    return std::find(cells.begin(), cells.end(), cellIndex) != cells.end();
}

void NodeEntity::toggleGridCellSelected(int cellIndex) {
    auto cells = getSelectedGridCells();
    int total = getGridRows() * getGridCols();
    if (cells.empty()) {
        for (int i = 0; i < total; ++i) {
            if (i != cellIndex)
                cells.push_back(i);
        }
    } else {
        auto it = std::find(cells.begin(), cells.end(), cellIndex);
        if (it != cells.end()) {
            cells.erase(it);
        } else {
            cells.push_back(cellIndex);
        }
        if (static_cast<int>(cells.size()) == total) {
            cells.clear();
        }
    }
    setSelectedGridCells(cells);
}

void NodeEntity::clearSelectedGridCells() {
    setSelectedGridCells({});
}

} // namespace Canvas
