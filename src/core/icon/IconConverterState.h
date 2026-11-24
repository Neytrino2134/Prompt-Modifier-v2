#pragma once
#include "IconEncoder.h"
#include "canvas/NodeEntity.h"

namespace Core::Icon {
// Icon Converter node data lives in node properties:
//   icon_slot_<size>  explicit image for one size (used as drawn, only fitted to the square)
//   icon_source       master image that fills every size without an explicit image
//   icon_connected    JSON array of images arriving on the input port (refreshed by the canvas)
//   icon_sharpen      "1"/"0" light sharpening of auto-generated 16-48 px sizes
//   icon_last_path    last saved .ico
struct IconConverterState {
    struct Slot {
        QImage image;
        bool custom = false;  // explicit image for this size (slot or exact-size connected image)
    };
    static QString slotPath(const Canvas::NodeEntity& node, int size);
    static void setSlotPath(Canvas::NodeEntity& node, int size, const QString& path);
    static QString sourcePath(const Canvas::NodeEntity& node);
    static void setSourcePath(Canvas::NodeEntity& node, const QString& path);
    static QStringList connected(const Canvas::NodeEntity& node);
    static bool sharpen(const Canvas::NodeEntity& node);
    static void setSharpen(Canvas::NodeEntity& node, bool value);
    // Pixel-art reduction settings (icon_main_color, icon_priority, icon_threshold, icon_smooth).
    // Colour, priority and smoothing are shared by the node; smart on/off and the transparency threshold are per size
    // (icon_smart_<size> default on, icon_alpha_on_<size> default off, icon_alpha_<size> default 50).
    static ReduceOptions reduceOptions(const Canvas::NodeEntity& node, int size);
    static void setReduceOptions(Canvas::NodeEntity& node, int size, const ReduceOptions& options);
    // Output smoothing, applied to the selected sizes on the way out (icon_aa_sizes "16,24,...", icon_aa_strength 1-100).
    static QList<int> smoothSizes(const Canvas::NodeEntity& node);
    static void setSmoothSizes(Canvas::NodeEntity& node, const QList<int>& sizes);
    static bool smoothingOn(const Canvas::NodeEntity& node, int size);
    static int smoothingStrength(const Canvas::NodeEntity& node);
    static void setSmoothingStrength(Canvas::NodeEntity& node, int strength);
    // The image a generated `size` would be reduced from (ignores that size's own explicit image); null if none.
    static QImage conversionSource(const Canvas::NodeEntity& node, int size);
    // Icon name (property icon_name): taken from a dropped file, editable by hand; the .ico is saved under it.
    static QString name(const Canvas::NodeEntity& node);
    static void setName(Canvas::NodeEntity& node, const QString& name);
    static QString fileSafeName(const QString& name); // without characters that are invalid in file names
    static QString lastPath(const Canvas::NodeEntity& node);
    static void setLastPath(Canvas::NodeEntity& node, const QString& path);
    // True when at least one image (slot, source or connected) is available.
    static bool hasAnyImage(const Canvas::NodeEntity& node);
    // Every size resolved from the explicit slots, exact-size connected images and the
    // best remaining image (smallest one that is large enough, else the largest).
    static QMap<int, Slot> resolve(const Canvas::NodeEntity& node);
    // Same as resolve(), reused until a source file, slot or setting changes (the painter calls it often).
    static QMap<int, Slot> resolveCached(const Canvas::NodeEntity& node);
    // What leaves the node: resolveCached() with the output smoothing applied to the selected sizes.
    // Only exports and the Output preview use it; the frames and the icon editor always see the unsmoothed pixels.
    static QMap<int, Slot> outputSlots(const Canvas::NodeEntity& node);
    // The loaded 256 px image (slot, exact connected image, else the master); empty if none.
    static QString path256(const Canvas::NodeEntity& node);
    // Drops every explicit image below 256 px and makes the 256 px image the master,
    // so all smaller sizes are regenerated from it.
    static bool convertFrom256(Canvas::NodeEntity& node, QString* error);
    // Replaces the node's images with the entries of an .ico file: each standard size
    // goes into its own frame (saved as PNG in `directory`); anything else becomes the
    // master. Returns the number of frames read, 0 on failure.
    static int loadIco(Canvas::NodeEntity& node, const QString& icoPath, const QString& directory, QString* error);
    static void clearAll(Canvas::NodeEntity& node);
    static bool exportPngs(const Canvas::NodeEntity& node, const QString& directory, QString* error);
    static bool exportIco(const Canvas::NodeEntity& node, const QString& path, QString* error);
};
}
