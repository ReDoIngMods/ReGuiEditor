#include "LayoutFilterProxy.hpp"

#include "LayoutTreeModel.hpp"

ui::LayoutFilterProxy::LayoutFilterProxy(QObject* parent) : QSortFilterProxyModel(parent) {
	this->setRecursiveFilteringEnabled(true);
}

void ui::LayoutFilterProxy::setFilterText(const QString& text) {
	const QString trimmed = text.trimmed();
	if (trimmed == this->filter_)
		return;

	this->beginFilterChange();
	this->filter_ = trimmed;
	this->endFilterChange(QSortFilterProxyModel::Direction::Rows);
}

bool ui::LayoutFilterProxy::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const {
	if (this->filter_.isEmpty())
		return true;

	const QAbstractItemModel* source = this->sourceModel();
	const QModelIndex index = source->index(sourceRow, 0, sourceParent);

	const QString name = source->data(index, LayoutTreeModel::NAME_ROLE).toString();
	const QString type = source->data(index, LayoutTreeModel::TYPE_ROLE).toString();
	return name.contains(this->filter_, Qt::CaseInsensitive) || type.contains(this->filter_, Qt::CaseInsensitive);
}
