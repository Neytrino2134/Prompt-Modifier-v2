#include "NodeEntity.h"
#include <algorithm>
#include <cmath>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QVariant>

namespace Canvas {

std::vector<NodeEntity::FrameItem> NodeEntity::getFrameItems() const {
    std::vector<FrameItem> items;
    std::string jsonStr = getProperty("frames_config", "");
    if (jsonStr.empty()) {
        FrameItem def;
        def.rect = QRectF(0.1, 0.1, 0.8, 0.8);
        def.name = "frame_1";
        items.push_back(def);
        return items;
    }
    if (jsonStr == "[]")
        return items;
    auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr));
    if (doc.isArray()) {
        int idx = 1;
        for (const auto &val : doc.array()) {
            auto obj = val.toObject();
            FrameItem fi;
            fi.rect = QRectF(obj["x"].toDouble(0.1), obj["y"].toDouble(0.1), obj["w"].toDouble(0.8),
                             obj["h"].toDouble(0.8));
            fi.name = obj["name"].toString(QString("frame_%1").arg(idx++)).toStdString();
            fi.cols = std::clamp(obj["cols"].toInt(1), 1, 20);
            fi.rows = std::clamp(obj["rows"].toInt(1), 1, 20);
            if (obj["col_dividers"].isArray()) {
                for (const auto &cd : obj["col_dividers"].toArray()) {
                    fi.colDividers.push_back(static_cast<float>(cd.toDouble()));
                }
            }
            if (obj["row_dividers"].isArray()) {
                for (const auto &rd : obj["row_dividers"].toArray()) {
                    fi.rowDividers.push_back(static_cast<float>(rd.toDouble()));
                }
            }
            if (obj["poly"].isArray()) {
                for (const auto &pt : obj["poly"].toArray()) {
                    const auto pair = pt.toArray();
                    if (pair.size() == 2)
                        fi.polygon.push_back({std::clamp(pair[0].toDouble(), 0.0, 1.0), std::clamp(pair[1].toDouble(), 0.0, 1.0)});
                }
                if (fi.polygon.size() < 3)
                    fi.polygon.clear();
                else {
                    fi.rect = polygonBounds(fi.polygon);
                    fi.cols = fi.rows = 1; // an N-gon is never split into a grid
                    fi.colDividers.clear();
                    fi.rowDividers.clear();
                }
            }
            items.push_back(fi);
        }
    }
    if (items.empty()) {
        FrameItem def;
        def.rect = QRectF(0.1, 0.1, 0.8, 0.8);
        def.name = "frame_1";
        items.push_back(def);
    }
    return items;
}

void NodeEntity::setFrameItems(const std::vector<FrameItem> &items) {
    QJsonArray arr;
    for (const auto &f : items) {
        QJsonObject obj;
        obj["x"] = f.rect.x();
        obj["y"] = f.rect.y();
        obj["w"] = f.rect.width();
        obj["h"] = f.rect.height();
        if (!f.name.empty())
            obj["name"] = QString::fromStdString(f.name);
        if (!f.polygon.empty()) {
            QJsonArray poly;
            for (const auto &pt : f.polygon)
                poly.append(QJsonArray{pt.x(), pt.y()});
            obj["poly"] = poly;
        }
        if (f.cols > 1)
            obj["cols"] = f.cols;
        if (f.rows > 1)
            obj["rows"] = f.rows;
        if (!f.colDividers.empty()) {
            QJsonArray cArr;
            for (float d : f.colDividers)
                cArr.append(d);
            obj["col_dividers"] = cArr;
        }
        if (!f.rowDividers.empty()) {
            QJsonArray rArr;
            for (float d : f.rowDividers)
                rArr.append(d);
            obj["row_dividers"] = rArr;
        }
        arr.append(obj);
    }
    setProperty("frames_config", QJsonDocument(arr).toJson(QJsonDocument::Compact).toStdString());
    markDirty();
}

std::vector<QRectF> NodeEntity::getFrames() const {
    auto items = getFrameItems();
    std::vector<QRectF> rects;
    for (const auto &item : items) {
        rects.push_back(item.rect);
    }
    return rects;
}

void NodeEntity::setFrames(const std::vector<QRectF> &frames) {
    auto existing = getFrameItems();
    std::vector<FrameItem> newItems;
    for (size_t i = 0; i < frames.size(); ++i) {
        FrameItem fi;
        if (i < existing.size()) {
            fi = existing[i];
            fi.rect = frames[i];
        } else {
            fi.rect = frames[i];
            fi.name = QString("frame_%1").arg(i + 1).toStdString();
        }
        newItems.push_back(fi);
    }
    setFrameItems(newItems);
}

void NodeEntity::addFrame(const QRectF &r) {
    auto items = getFrameItems();
    FrameItem fi;
    fi.rect = r;
    fi.name = QString("frame_%1").arg(items.size() + 1).toStdString();
    items.push_back(fi);
    setFrameItems(items);
    m_selectedFrameIndex = static_cast<int>(items.size() - 1);
    markDirty();
}

void NodeEntity::deleteSelectedFrame() {
    auto items = getFrameItems();
    if (items.empty())
        return;
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size())) {
        items.erase(items.begin() + m_selectedFrameIndex);
        if (m_selectedFrameIndex >= static_cast<int>(items.size())) {
            m_selectedFrameIndex = static_cast<int>(items.size()) - 1;
        }
        setFrameItems(items);
        markDirty();
    }
}

void NodeEntity::duplicateSelectedFrame() {
    auto items = getFrameItems();
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size())) {
        FrameItem copy = items[m_selectedFrameIndex];
        const double dx = std::min(0.05, 1.0 - copy.rect.right()), dy = std::min(0.05, 1.0 - copy.rect.bottom());
        if (!copy.polygon.empty()) {
            for (auto &pt : copy.polygon)
                pt += QPointF(dx, dy);
            copy.rect = polygonBounds(copy.polygon);
        } else
        copy.rect = QRectF(std::min(0.85, copy.rect.x() + 0.05), std::min(0.85, copy.rect.y() + 0.05),
                           copy.rect.width(), copy.rect.height());
        copy.name = QString("%1_copy").arg(QString::fromStdString(copy.name)).toStdString();
        items.push_back(copy);
        setFrameItems(items);
        m_selectedFrameIndex = static_cast<int>(items.size() - 1);
        markDirty();
    }
}

void NodeEntity::clearAllFrames() {
    setFrameItems({});
    m_selectedFrameIndex = -1;
    markDirty();
}

void NodeEntity::updateSelectedFrameDimensions(float w, float h) {
    auto items = getFrameItems();
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size())) {
        float nw = std::clamp(w, 0.05f, 1.0f - static_cast<float>(items[m_selectedFrameIndex].rect.x()));
        float nh = std::clamp(h, 0.05f, 1.0f - static_cast<float>(items[m_selectedFrameIndex].rect.y()));
        items[m_selectedFrameIndex].rect.setWidth(nw);
        items[m_selectedFrameIndex].rect.setHeight(nh);
        setFrameItems(items);
        markDirty();
    }
}

void NodeEntity::applyAspectToSelectedFrame(const std::string &aspect) {
    auto items = getFrameItems();
    if (m_selectedFrameIndex < 0 || m_selectedFrameIndex >= static_cast<int>(items.size()))
        return;
    auto &fi = items[m_selectedFrameIndex];
    if (aspect == "full") {
        fi.rect = QRectF(0.0, 0.0, 1.0, 1.0);
    } else {
        float ratio = 1.0f;
        if (aspect == "16:9")
            ratio = 9.0f / 16.0f;
        else if (aspect == "9:16")
            ratio = 16.0f / 9.0f;
        else if (aspect == "4:3")
            ratio = 3.0f / 4.0f;
        else if (aspect == "3:4")
            ratio = 4.0f / 3.0f;
        else if (aspect == "1:1")
            ratio = 1.0f;
        float newH = fi.rect.width() * ratio;
        if (fi.rect.y() + newH > 1.0) {
            newH = 1.0 - fi.rect.y();
            fi.rect.setWidth(newH / ratio);
        }
        fi.rect.setHeight(newH);
    }
    setFrameItems(items);
    markDirty();
}

void NodeEntity::updateSelectedFrameGrid(int cols, int rows) {
    auto items = getFrameItems();
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size()) &&
        items[m_selectedFrameIndex].polygon.empty()) {
        items[m_selectedFrameIndex].cols = std::clamp(cols, 1, 20);
        items[m_selectedFrameIndex].rows = std::clamp(rows, 1, 20);
        items[m_selectedFrameIndex].colDividers.clear();
        items[m_selectedFrameIndex].rowDividers.clear();
        setFrameItems(items);
        markDirty();
    }
}

void NodeEntity::applyFramesPresetLayout(int rows, int cols) {
    if (rows <= 0 || cols <= 0)
        return;
    std::vector<FrameItem> newFrames;
    float w = 1.0f / cols;
    float h = 1.0f / rows;
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            FrameItem fi;
            fi.rect = QRectF(c * w, r * h, w, h);
            fi.name = QString("frame_%1").arg(r * cols + c + 1).toStdString();
            newFrames.push_back(fi);
        }
    }
    setFrameItems(newFrames);
    m_selectedFrameIndex = 0;
    markDirty();
}

void NodeEntity::setSelectedFrameName(const std::string &name) {
    auto items = getFrameItems();
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size())) {
        items[m_selectedFrameIndex].name = name;
        setFrameItems(items);
        markDirty();
    }
}

std::string NodeEntity::getSelectedFrameName() const {
    auto items = getFrameItems();
    if (m_selectedFrameIndex >= 0 && m_selectedFrameIndex < static_cast<int>(items.size())) {
        return items[m_selectedFrameIndex].name;
    }
    return "";
}

std::vector<std::pair<QRectF, QString>> NodeEntity::computeFrameSliceRects() const {
    std::vector<std::pair<QRectF, QString>> result;
    auto items = getFrameItems();
    for (size_t i = 0; i < items.size(); ++i) {
        const auto &f = items[i];
        QString framePrefix =
            f.name.empty() ? QString("frame_%1").arg(i + 1) : QString::fromStdString(f.name);
        int cols = std::clamp(f.cols, 1, 20);
        int rows = std::clamp(f.rows, 1, 20);
        if (cols == 1 && rows == 1) {
            result.push_back({f.rect, framePrefix});
        } else {
            std::vector<double> xs{0.0};
            if (f.colDividers.size() == size_t(cols - 1)) {
                for (float d : f.colDividers)
                    xs.push_back(std::clamp(double(d), 0.0, 1.0));
            } else {
                for (int c = 1; c < cols; ++c)
                    xs.push_back(double(c) / cols);
            }
            std::sort(xs.begin(), xs.end());
            xs.push_back(1.0);

            std::vector<double> ys{0.0};
            if (f.rowDividers.size() == size_t(rows - 1)) {
                for (float d : f.rowDividers)
                    ys.push_back(std::clamp(double(d), 0.0, 1.0));
            } else {
                for (int r = 1; r < rows; ++r)
                    ys.push_back(double(r) / rows);
            }
            std::sort(ys.begin(), ys.end());
            ys.push_back(1.0);

            for (int r = 0; r < rows; ++r) {
                for (int c = 0; c < cols; ++c) {
                    float subX = f.rect.x() + float(xs[c]) * f.rect.width();
                    float subY = f.rect.y() + float(ys[r]) * f.rect.height();
                    float subW = float(xs[c + 1] - xs[c]) * f.rect.width();
                    float subH = float(ys[r + 1] - ys[r]) * f.rect.height();
                    result.push_back({QRectF(subX, subY, subW, subH),
                                      QString("%1_r%2c%3").arg(framePrefix).arg(r + 1).arg(c + 1)});
                }
            }
        }
    }
    return result;
}

std::vector<std::vector<QPointF>> NodeEntity::computeFrameSlicePolygons() const {
    std::vector<std::vector<QPointF>> result;
    for (const auto &f : getFrameItems()) {
        const size_t count = f.polygon.empty() ? size_t(std::clamp(f.cols, 1, 20)) * size_t(std::clamp(f.rows, 1, 20)) : 1;
        for (size_t i = 0; i < count; ++i)
            result.push_back(f.polygon);
    }
    return result;
}

QRectF NodeEntity::polygonBounds(const std::vector<QPointF> &points) {
    if (points.empty())
        return {};
    double minX = 1, minY = 1, maxX = 0, maxY = 0;
    for (const auto &pt : points) {
        minX = std::min(minX, pt.x());
        minY = std::min(minY, pt.y());
        maxX = std::max(maxX, pt.x());
        maxY = std::max(maxY, pt.y());
    }
    return QRectF(minX, minY, std::max(0.01, maxX - minX), std::max(0.01, maxY - minY));
}

std::vector<QPointF> NodeEntity::getPolygonDraft() const {
    std::vector<QPointF> points;
    const auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(getProperty("poly_draft", "[]")));
    for (const auto &value : doc.array()) {
        const auto pair = value.toArray();
        if (pair.size() == 2)
            points.push_back({pair[0].toDouble(), pair[1].toDouble()});
    }
    return points;
}

void NodeEntity::setPolygonDraft(const std::vector<QPointF> &points) {
    QJsonArray arr;
    for (const auto &pt : points)
        arr.append(QJsonArray{pt.x(), pt.y()});
    setProperty("poly_draft", points.empty() ? std::string("[]") : QJsonDocument(arr).toJson(QJsonDocument::Compact).toStdString());
    markDirty();
}

void NodeEntity::addPolygonFrame(const std::vector<QPointF> &points) {
    if (points.size() < 3)
        return;
    auto items = getFrameItems();
    FrameItem fi;
    fi.polygon = points;
    fi.rect = polygonBounds(points);
    fi.name = QString("frame_%1").arg(items.size() + 1).toStdString();
    items.push_back(fi);
    setFrameItems(items);
    m_selectedFrameIndex = static_cast<int>(items.size() - 1);
    markDirty();
}

} // namespace Canvas
