#pragma once
#include <QtCore/QSortFilterProxyModel>
#include <QtCore/QString>

namespace ui {
	class LayoutFilterProxy : public QSortFilterProxyModel {
		Q_OBJECT

		QString filter_;
	protected:
		[[nodiscard]] bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
	public:
		explicit LayoutFilterProxy(QObject* parent);

		void setFilterText(const QString& text);
		[[nodiscard]] bool hasFilter() const { return !this->filter_.isEmpty(); }
	};
}
