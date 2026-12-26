#pragma once
#include <Base/Uuid/Uuid.hpp>
#include <Editor/Document/LayoutTypes.hpp>

#include <QtCore/QAbstractItemModel>

#include <optional>
#include <unordered_map>

namespace editor {
	class Document;
}

namespace ui {
	struct UuidHash {
		[[nodiscard]] size_t operator()(const base::Uuid& id) const noexcept {
			size_t hash = 14695981039346656037ull;
			for (const uint8_t byte : id.bytes)
				hash = (hash ^ byte) * 1099511628211ull;

			return hash;
		}
	};

	// The root of the layout is the only top level row; it cannot be moved or deleted.
	class LayoutTreeModel : public QAbstractItemModel {
		Q_OBJECT

		editor::Document& document_;

		// Point into document_.getLayoutTree(); valid until the next reload().
		std::unordered_map<const editor::LayoutTreeNode*, const editor::LayoutTreeNode*> parents_;
		std::unordered_map<base::Uuid, const editor::LayoutTreeNode*, UuidHash> nodesById_;

		[[nodiscard]] const editor::LayoutTreeNode* getRoot() const;
		[[nodiscard]] const editor::LayoutTreeNode* nodeFor(const QModelIndex& index) const;
		[[nodiscard]] const editor::LayoutTreeNode* nodeOrRoot(const QModelIndex& index) const;
		[[nodiscard]] int rowOf(const editor::LayoutTreeNode& node) const;

		// The new parent and the 1-based index among its children without the dragged widget.
		struct DropTarget {
			base::Uuid sourceId;
			base::Uuid parentId;
			int index = 1;
		};
		[[nodiscard]] std::optional<DropTarget> resolveDrop(const QMimeData* data, int row, const QModelIndex& parent) const;

		// Children of `parent` before `child`, not counting `ignored`.
		[[nodiscard]] static int countChildrenBefore(const editor::LayoutTreeNode& parent, const editor::LayoutTreeNode& child, const base::Uuid& ignored);
		[[nodiscard]] static int countChildren(const editor::LayoutTreeNode& parent, const base::Uuid& ignored);
		static void collect(const editor::LayoutTreeNode& node, std::unordered_map<const editor::LayoutTreeNode*, const editor::LayoutTreeNode*>& parents, std::unordered_map<base::Uuid, const editor::LayoutTreeNode*, UuidHash>& nodesById);
	public:
		static constexpr int TYPE_ROLE = Qt::UserRole + 1;
		static constexpr int NAME_ROLE = Qt::UserRole + 2; // the real name, empty when unnamed
		static constexpr const char* MIME_TYPE = "application/x-regui-widget";

		// What the toolbox drags: the type name of a widget to create where it is dropped.
		static constexpr const char* TYPE_MIME_TYPE = "application/x-regui-widget-type";

		LayoutTreeModel(editor::Document& document, QObject* parent);

		// Call after the document tree changed.
		void reload();

		[[nodiscard]] std::optional<base::Uuid> idFor(const QModelIndex& index) const;
		[[nodiscard]] QModelIndex indexForId(const base::Uuid& id) const;
		[[nodiscard]] base::Uuid getRootId() const;

		[[nodiscard]] QModelIndex index(int row, int column, const QModelIndex& parent = {}) const override;
		[[nodiscard]] QModelIndex parent(const QModelIndex& child) const override;
		[[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
		[[nodiscard]] int columnCount(const QModelIndex& parent = {}) const override;
		[[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
		[[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;
		// A new name for the selected widget; the row of another widget cannot be renamed.
		bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;

		[[nodiscard]] Qt::DropActions supportedDropActions() const override;
		[[nodiscard]] QStringList mimeTypes() const override;
		[[nodiscard]] QMimeData* mimeData(const QModelIndexList& indexes) const override;
		[[nodiscard]] bool canDropMimeData(const QMimeData* data, Qt::DropAction action, int row, int column, const QModelIndex& parent) const override;
		// Always returns false: the tree is rebuilt from the document, the view must never remove rows itself.
		bool dropMimeData(const QMimeData* data, Qt::DropAction action, int row, int column, const QModelIndex& parent) override;
	};
}
