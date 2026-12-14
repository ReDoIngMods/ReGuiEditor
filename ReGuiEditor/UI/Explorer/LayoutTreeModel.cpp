#include "LayoutTreeModel.hpp"

#include <Editor/Document/Document.hpp>

#include <QtCore/QMimeData>

#include <algorithm>
#include <string>

int ui::LayoutTreeModel::countChildrenBefore(const editor::LayoutTreeNode& parent, const editor::LayoutTreeNode& child, const base::Uuid& ignored) {
	int count = 0;
	for (const editor::LayoutTreeNode& sibling : parent.children) {
		if (&sibling == &child)
			break;

		if (sibling.uniqueId != ignored)
			++count;
	}

	return count;
}

int ui::LayoutTreeModel::countChildren(const editor::LayoutTreeNode& parent, const base::Uuid& ignored) {
	return static_cast<int>(std::count_if(parent.children.begin(), parent.children.end(), [&](const editor::LayoutTreeNode& child) -> bool {
		return child.uniqueId != ignored;
	}));
}

void ui::LayoutTreeModel::collect(const editor::LayoutTreeNode& node, std::unordered_map<const editor::LayoutTreeNode*, const editor::LayoutTreeNode*>& parents, std::unordered_map<base::Uuid, const editor::LayoutTreeNode*, UuidHash>& nodesById) {
	nodesById[node.uniqueId] = &node;
	for (const editor::LayoutTreeNode& child : node.children) {
		parents[&child] = &node;
		collect(child, parents, nodesById);
	}
}

ui::LayoutTreeModel::LayoutTreeModel(editor::Document& document, QObject* parent) : QAbstractItemModel(parent), document_(document) {
	this->reload();
}

const editor::LayoutTreeNode* ui::LayoutTreeModel::getRoot() const {
	const std::optional<editor::LayoutTreeNode>& tree = this->document_.getLayoutTree();
	return tree ? &*tree : nullptr;
}

const editor::LayoutTreeNode* ui::LayoutTreeModel::nodeFor(const QModelIndex& index) const {
	if (!index.isValid())
		return this->getRoot();

	return static_cast<const editor::LayoutTreeNode*>(index.internalPointer());
}

void ui::LayoutTreeModel::reload() {
	this->beginResetModel();

	this->parents_.clear();
	this->nodesById_.clear();
	if (const editor::LayoutTreeNode* root = this->getRoot())
		collect(*root, this->parents_, this->nodesById_);

	this->endResetModel();
}

std::optional<base::Uuid> ui::LayoutTreeModel::idFor(const QModelIndex& index) const {
	if (!index.isValid())
		return std::nullopt;

	return this->nodeFor(index)->uniqueId;
}

QModelIndex ui::LayoutTreeModel::indexForId(const base::Uuid& id) const {
	const auto found = this->nodesById_.find(id);
	if (found == this->nodesById_.end())
		return {};

	const editor::LayoutTreeNode* node = found->second;
	const auto parentFound = this->parents_.find(node);
	if (parentFound == this->parents_.end())
		return {};

	const editor::LayoutTreeNode* parent = parentFound->second;
	const int row = static_cast<int>(node - parent->children.data());
	return this->createIndex(row, 0, node);
}

base::Uuid ui::LayoutTreeModel::getRootId() const {
	const editor::LayoutTreeNode* root = this->getRoot();
	return root ? root->uniqueId : base::Uuid{};
}

QModelIndex ui::LayoutTreeModel::index(int row, int column, const QModelIndex& parent) const {
	if (row < 0 || column != 0)
		return {};

	const editor::LayoutTreeNode* parentNode = this->nodeFor(parent);
	if (!parentNode || static_cast<size_t>(row) >= parentNode->children.size())
		return {};

	return this->createIndex(row, column, &parentNode->children[static_cast<size_t>(row)]);
}

QModelIndex ui::LayoutTreeModel::parent(const QModelIndex& child) const {
	if (!child.isValid())
		return {};

	const editor::LayoutTreeNode* node = this->nodeFor(child);
	const auto parentFound = this->parents_.find(node);
	if (parentFound == this->parents_.end())
		return {};

	const editor::LayoutTreeNode* parent = parentFound->second;
	const auto grandParentFound = this->parents_.find(parent);
	if (grandParentFound == this->parents_.end())
		return {};

	const editor::LayoutTreeNode* grandParent = grandParentFound->second;
	const int row = static_cast<int>(parent - grandParent->children.data());
	return this->createIndex(row, 0, parent);
}

int ui::LayoutTreeModel::rowCount(const QModelIndex& parent) const {
	if (parent.isValid() && parent.column() != 0)
		return 0;

	const editor::LayoutTreeNode* node = this->nodeFor(parent);
	return node ? static_cast<int>(node->children.size()) : 0;
}

int ui::LayoutTreeModel::columnCount(const QModelIndex&) const {
	return 1;
}

QVariant ui::LayoutTreeModel::data(const QModelIndex& index, int role) const {
	if (!index.isValid())
		return {};

	const editor::LayoutTreeNode& node = *this->nodeFor(index);
	switch (role) {
	case Qt::DisplayRole:
		return node.name.empty() ? QString("(unnamed)") : QString::fromStdString(node.name);
	case Qt::ToolTipRole:
		return QString::fromStdString(node.typeDisplayName);
	case NAME_ROLE:
		return QString::fromStdString(node.name);
	case TYPE_ROLE:
		return QString::fromStdString(node.typeDisplayName);
	default:
		return {};
	}
}

Qt::ItemFlags ui::LayoutTreeModel::flags(const QModelIndex& index) const {
	if (!index.isValid())
		return Qt::ItemIsDropEnabled;

	Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled;
	if (this->nodeFor(index)->allowsChildren)
		flags |= Qt::ItemIsDropEnabled;

	return flags;
}

Qt::DropActions ui::LayoutTreeModel::supportedDropActions() const {
	return Qt::MoveAction;
}

QStringList ui::LayoutTreeModel::mimeTypes() const {
	return { MIME_TYPE };
}

QMimeData* ui::LayoutTreeModel::mimeData(const QModelIndexList& indexes) const {
	for (const QModelIndex& index : indexes) {
		const std::optional<base::Uuid> id = this->idFor(index);
		if (!id)
			continue;

		QMimeData* data = new QMimeData();
		data->setData(MIME_TYPE, QByteArray::fromStdString(id->toString()));
		return data;
	}

	return nullptr;
}

std::optional<ui::LayoutTreeModel::DropTarget> ui::LayoutTreeModel::resolveDrop(const QMimeData* data, int row, const QModelIndex& parent) const {
	const editor::LayoutTreeNode* root = this->getRoot();
	if (!root || !data || !data->hasFormat(MIME_TYPE))
		return std::nullopt;

	const std::optional<base::Uuid> sourceId = base::Uuid::fromString(data->data(MIME_TYPE).toStdString());
	if (!sourceId)
		return std::nullopt;

	const auto sourceFound = this->nodesById_.find(*sourceId);
	if (sourceFound == this->nodesById_.end() || sourceFound->second == root)
		return std::nullopt;

	const editor::LayoutTreeNode& source = *sourceFound->second;
	const editor::LayoutTreeNode& parentNode = *this->nodeFor(parent);
	if (!parentNode.allowsChildren)
		return std::nullopt;

	if (editor::Document::findLayoutNode(source, parentNode.uniqueId))
		return std::nullopt;

	DropTarget target;
	target.sourceId = *sourceId;
	target.parentId = parentNode.uniqueId;

	if (row >= 0 && static_cast<size_t>(row) < parentNode.children.size())
		target.index = countChildrenBefore(parentNode, parentNode.children[static_cast<size_t>(row)], *sourceId) + 1;
	else
		target.index = countChildren(parentNode, *sourceId) + 1;

	return target;
}

bool ui::LayoutTreeModel::canDropMimeData(const QMimeData* data, Qt::DropAction action, int row, int, const QModelIndex& parent) const {
	return action == Qt::MoveAction && this->resolveDrop(data, row, parent).has_value();
}

bool ui::LayoutTreeModel::dropMimeData(const QMimeData* data, Qt::DropAction action, int row, int, const QModelIndex& parent) {
	if (action != Qt::MoveAction)
		return false;

	if (const std::optional<DropTarget> target = this->resolveDrop(data, row, parent))
		static_cast<void>(this->document_.moveWidget(target->sourceId, target->parentId, target->index));

	return false;
}
