#include "ProductCatalog.h"
#include "core/ToolRegistry.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMutex>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

namespace MeshFlow::Projects {
namespace {
QMutex& catalogLock() {static QMutex mutex;return mutex;}
QString clean(const QString& path) {
    return path.trimmed().isEmpty()?QString():QDir::cleanPath(QDir::fromNativeSeparators(path.trimmed()));
}
bool same(const QString& a,const QString& b) {return a.compare(b,Qt::CaseInsensitive)==0;}
QString line(const QJsonObject& product) {
    return QStringLiteral("- %1 – %2").arg(product.value("title").toString(),product.value("url").toString());
}
}

ProductCatalog::ProductCatalog(QString file):m_file(file.isEmpty()?defaultFile():std::move(file)) {}
QString ProductCatalog::defaultFile() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(QStringLiteral("products.json"));
}
QJsonArray ProductCatalog::products() const {
    QMutexLocker locker(&catalogLock());
    QFile file(m_file);
    if(!file.open(QIODevice::ReadOnly))return {};
    return QJsonDocument::fromJson(file.readAll()).object().value("products").toArray();
}
bool ProductCatalog::write(const QJsonArray& products,QString* error) const {
    QMutexLocker locker(&catalogLock());
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile file(m_file);
    if(!file.open(QIODevice::WriteOnly)
       || file.write(QJsonDocument(QJsonObject{{"schema",1},{"products",products}}).toJson(QJsonDocument::Indented))<0 || !file.commit()) {
        if(error)*error=QStringLiteral("Cannot write %1").arg(QDir::toNativeSeparators(m_file));
        return false;
    }
    return true;
}

QJsonObject ProductCatalog::save(const QJsonObject& input,QString* error) {
    const QString title=input.value("title").toString().simplified();
    const QString link=input.value("url").toString().trimmed();
    const QUrl url(link,QUrl::StrictMode);
    if(title.isEmpty()) {if(error)*error=QStringLiteral("The product needs a title.");return {};}
    if(!url.isValid() || url.host().isEmpty() || (url.scheme()!=QLatin1String("https") && url.scheme()!=QLatin1String("http"))) {
        if(error)*error=QStringLiteral("The link must be a web address such as https://www.fab.com/listings/<id>.");
        return {};
    }
    auto list=products();
    const QString id=input.value("id").toString();
    int found=-1;
    for(int i=0;i<list.size();++i) {
        const auto entry=list.at(i).toObject();
        if(!id.isEmpty()?entry.value("id").toString()==id:same(entry.value("url").toString(),link))found=i;
    }
    if(!id.isEmpty() && found<0) {if(error)*error=QStringLiteral("No product %1 in the catalog.").arg(id);return {};}
    for(int i=0;i<list.size();++i)
        if(i!=found && same(list.at(i).toObject().value("url").toString(),link)) {
            if(error)*error=QStringLiteral("Another product already has this link.");
            return {};
        }
    const QString now=QDateTime::currentDateTime().toString(Qt::ISODate);
    QJsonObject entry=found>=0?list.at(found).toObject():QJsonObject{{"id",QUuid::createUuid().toString(QUuid::Id128).left(12)},{"added_at",now}};
    entry.insert("title",title);
    entry.insert("url",link);
    // Keys left out keep their value.
    for(const auto* key:{"theme","note"})
        if(input.contains(QLatin1String(key)))entry.insert(QLatin1String(key),input.value(QLatin1String(key)).toString().simplified());
    if(input.contains("pack_root"))entry.insert("pack_root",clean(input.value("pack_root").toString()));
    const QString kind=input.value("kind").toString(entry.value("kind").toString());
    entry.insert("kind",kind==QLatin1String("other") || (kind.isEmpty() && entry.value("pack_root").toString().isEmpty())?"other":"pack");
    entry.insert("updated_at",now);
    // One pack, one product: the link moves to the entry just saved.
    const QString root=entry.value("pack_root").toString();
    for(int i=0;i<list.size();++i) {
        auto other=list.at(i).toObject();
        if(i!=found && !root.isEmpty() && same(other.value("pack_root").toString(),root)) {other.insert("pack_root",QString());list[i]=other;}
    }
    if(found>=0)list[found]=entry;else list.append(entry);
    return write(list,error)?entry:QJsonObject();
}

bool ProductCatalog::remove(const QString& id,QString* error) {
    auto list=products();
    for(int i=0;i<list.size();++i)
        if(list.at(i).toObject().value("id").toString()==id) {
            list.removeAt(i);
            return write(list,error);
        }
    if(error)*error=QStringLiteral("No product %1 in the catalog.").arg(id);
    return false;
}

QJsonObject productOfPack(const QJsonArray& products,const QString& packRoot) {
    const QString root=clean(packRoot);
    if(!root.isEmpty())
        for(const auto& value:products)if(same(value.toObject().value("pack_root").toString(),root))return value.toObject();
    return {};
}

QJsonArray relatedProducts(const QJsonArray& products,const QString& packRoot,const QString& theme) {
    const auto own=productOfPack(products,packRoot);
    const QString wanted=theme.isEmpty()?own.value("theme").toString():theme;
    QJsonArray first,rest;
    for(const auto& value:products) {
        const auto product=value.toObject();
        if(!own.isEmpty() && product.value("id")==own.value("id"))continue;
        (!wanted.isEmpty() && same(product.value("theme").toString(),wanted)?first:rest).append(product);
    }
    for(const auto& value:std::as_const(rest))first.append(value);
    return first;
}

QString relatedBlock(const QJsonArray& products,const QString& theme) {
    QStringList themed,others;
    for(const auto& value:products) {
        const auto product=value.toObject();
        (!theme.isEmpty() && same(product.value("theme").toString(),theme)?themed:others)<<line(product);
    }
    if(themed.isEmpty() && others.isEmpty())return {};
    QStringList block{QString::fromLatin1(RelatedHeading)};
    if(!themed.isEmpty())block<<QStringLiteral("### More %1 packs").arg(theme)<<themed;
    if(!others.isEmpty()) {
        if(!themed.isEmpty())block<<QStringLiteral("### Other products");
        block<<others;
    }
    return block.join('\n');
}

QString withRelatedBlock(const QString& description,const QString& block) {
    QString text=description;
    text.replace(QStringLiteral("\r\n"),QStringLiteral("\n"));
    const int at=text.indexOf(QLatin1String(RelatedHeading));
    if(at>=0) {
        // The block ends where the next section of the same level starts.
        static const QRegularExpression next(QStringLiteral("\\n## "));
        const auto end=next.match(text,at+int(qstrlen(RelatedHeading)));
        text.remove(at,(end.hasMatch()?end.capturedStart()+1:text.size())-at);
    }
    while(text.endsWith('\n') || text.endsWith(' '))text.chop(1);
    if(block.isEmpty())return text;
    return text.isEmpty()?block:text+QStringLiteral("\n\n")+block;
}

void registerProductTools(ToolRegistry& registry,const QString& catalogFile) {
    const auto text=[](const QString& description){return QJsonObject{{"type","string"},{"description",description}};};
    const auto add=[&registry](const QString& id,const QString& module,const QString& title,const QString& description,const QJsonObject& properties,
                               const QStringList& required,const QStringList& paths,bool writes,ToolHandler handler) {
        ToolDescriptor d;
        d.id=id;d.module=module;d.title=title;d.description=description;
        d.inputSchema={{"type","object"},{"properties",properties},{"required",QJsonArray::fromStringList(required)}};
        d.pathArguments=paths;d.writesFiles=writes;d.requiresConfirmation=writes;
        registry.registerTool(d,std::move(handler));
    };
    add("products.list","projects","Product Catalog","Products with their store links, themes and packs. Read-only.",{},{},{},false,
        [catalogFile](const QJsonObject&,ToolContext&){
            const ProductCatalog catalog(catalogFile);
            return ToolResult::success({{"file",catalog.file()},{"products",catalog.products()}});
        });
    add("products.save","projects","Save Product","Add a product or update it (by id, else by its link). The link is what the user gave "
        "or the published page; never invent one.",
        {{"id",text("Existing entry; omit to add")},{"title",text("Product name")},{"url",text("Public store link")},
         {"kind",text("pack or other")},{"theme",text("Series the product belongs to, e.g. Desert Rocks")},
         {"pack_root",text("Pack folder of a pack product")},{"note",text("Free text")}},
        {"title","url"},{"pack_root"},true,[catalogFile](const QJsonObject& args,ToolContext&){
            QString error;
            const auto entry=ProductCatalog(catalogFile).save(args,&error);
            return entry.isEmpty()?ToolResult::failure(error):ToolResult::success(entry);
        });
    add("products.remove","projects","Remove Product","Remove an entry from the catalog; the store page is not touched.",
        {{"id",text("Entry id from products.list")}},{"id"},{},true,[catalogFile](const QJsonObject& args,ToolContext&){
            QString error;
            if(!ProductCatalog(catalogFile).remove(args.value("id").toString(),&error))return ToolResult::failure(error);
            return ToolResult::success({{"id",args.value("id")}});
        });
    add("listing.related","listing_editor","Related Products for a Listing",
        "The \"More from MeshFlow\" Markdown block for a pack's listing from the product catalog (same theme first), and the given "
        "description with that block set. Read-only: save the listing with listing.save.",
        {{"pack_root",text("The pack whose listing is written")},{"theme",text("Series; default: the pack's product theme")},
         {"ids",QJsonObject{{"type","array"},{"items",QJsonObject{{"type","string"}}},{"description","Products to link; default: all others"}}},
         {"description",text("Listing description to put the block into")}},
        {"pack_root"},{"pack_root"},false,[catalogFile](const QJsonObject& args,ToolContext&){
            const auto catalog=ProductCatalog(catalogFile).products();
            const QString root=args.value("pack_root").toString();
            QString theme=args.value("theme").toString();
            if(theme.isEmpty())theme=productOfPack(catalog,root).value("theme").toString();
            auto chosen=relatedProducts(catalog,root,theme);
            if(args.contains("ids")) {
                QStringList ids;
                for(const auto& id:args.value("ids").toArray())ids<<id.toString();
                QJsonArray kept;
                for(const auto& value:std::as_const(chosen))if(ids.contains(value.toObject().value("id").toString()))kept.append(value);
                chosen=kept;
            }
            const QString block=relatedBlock(chosen,theme);
            QJsonObject data{{"theme",theme},{"products",chosen},{"block",block}};
            if(args.contains("description"))data.insert("description",withRelatedBlock(args.value("description").toString(),block));
            return ToolResult::success(data);
        });
}
}
