#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace MeshFlow {class ToolRegistry;}

// The catalog of published products with their store links: <AppLocalData>/products.json.
// An entry: {id, title, url, kind: pack|other, theme, pack_root, note, added_at, updated_at}.
// Listings link to related products with a block built from it.
namespace MeshFlow::Projects {

class ProductCatalog {
public:
    explicit ProductCatalog(QString file=defaultFile());
    static QString defaultFile();
    QString file() const {return m_file;}
    QJsonArray products() const;
    // Adds or updates (by id, else by the same url) and returns the stored entry; empty with
    // an error when the title or the link is not usable.
    QJsonObject save(const QJsonObject& product,QString* error);
    bool remove(const QString& id,QString* error);
private:
    bool write(const QJsonArray& products,QString* error) const;
    QString m_file;
};

// The product of a pack folder, empty when it has none.
QJsonObject productOfPack(const QJsonArray& products,const QString& packRoot);
// The catalog without the pack's own product, products of the same theme first.
QJsonArray relatedProducts(const QJsonArray& products,const QString& packRoot,const QString& theme={});

inline constexpr auto RelatedHeading="## More from MeshFlow";
// The Markdown block of these products: the theme's packs, then the rest; empty for none.
// Links are written out as text, so they stay visible in any editor.
QString relatedBlock(const QJsonArray& products,const QString& theme={});
// The description with that block set: an older block is replaced, an empty one removed.
QString withRelatedBlock(const QString& description,const QString& block);

// products.list / products.save / products.remove / listing.related
void registerProductTools(ToolRegistry& registry,const QString& catalogFile={});
}
