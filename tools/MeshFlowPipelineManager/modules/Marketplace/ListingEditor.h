#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace MeshFlow { class ToolRegistry; }

// Listing Editor: the production step that prepares a pack's Fab listing data before upload.
// A listing is the FAB Publisher Assistant product manifest (title, description, category, tags,
// prices, AI disclosure; files from <pack>/Output). It is stored as a MeshFlow preset (ListingPresets.h)
// and as <pack>/Marketplace/FabListing.json, which market.fill_info loads.
//
// Agents work through the listing.* tools (no UI): listing.facts gives the numbers the text must
// state, listing.template the structure and rules, listing.validate the Fab checks, listing.save
// writes the preset and the pack copy. The Listing Editor page shows the same data live.
namespace MeshFlow::Market {

// Fab limits and house rules the editor and the tools check.
constexpr int kTitleMaxLength=80;
constexpr int kTagsMax=20;

// A manifest with every field the fill step reads, the description in the house structure
// (Pack Contents, Included Formats, Technical Details, Perfect For) and {placeholders}.
QJsonObject listingTemplate();
// Human-readable rules (title length, single-word tags, ...), also shown in the editor.
QJsonArray listingRules();
// Numbers taken from <pack>/Output reports (ProjectInfoUE/UEFN, MeshInfo) and archives.
QJsonObject packFacts(const QString& packRoot);
// Errors block saving through the agent tool; warnings are shown.
QStringList validateListing(const QJsonObject& manifest,QStringList* warnings=nullptr);
// files.* from the pack's Output archives (Unreal project, exchange formats).
QJsonObject withPackFiles(QJsonObject manifest,const QString& packRoot);
// Missing structural keys (schemaVersion, fab, pricing defaults, categoryPath from category).
QJsonObject normalizedListing(QJsonObject manifest);
// Every pack MeshFlow keeps a preset for: {pack, pack_root, title, saved_at, listing_id, versions}.
QJsonArray listPresets();

void registerListingTools(ToolRegistry& registry);
}
