#pragma once
#include <QtCore/QPointF>
#include <QtCore/QSizeF>

#include <algorithm>

namespace ui {
	// Pan and zoom of the canvas. Points are in logical view pixels; `pan` is the canvas point at the top left corner of the view.
	class ViewportCamera {
	public:
		static constexpr float MIN_ZOOM = 0.1f;
		static constexpr float MAX_ZOOM = 1000.0f;

		QPointF pan = { 0.0, 0.0 };
		float zoom = 1.0f;

		void setZoom(float newZoom) {
			this->zoom = std::clamp(newZoom, MIN_ZOOM, MAX_ZOOM);
		}

		void zoomBy(float factor) {
			this->setZoom(this->zoom * factor);
		}

		void resetZoom() {
			this->zoom = 1.0f;
		}

		void resetPan() {
			this->pan = { 0.0, 0.0 };
		}

		void zoomAt(float factor, const QPointF& anchor) {
			const QPointF contentUnderAnchor = {
				this->pan.x() + anchor.x() / this->zoom,
				this->pan.y() + anchor.y() / this->zoom
			};

			this->zoomBy(factor);

			this->pan = {
				contentUnderAnchor.x() - anchor.x() / this->zoom,
				contentUnderAnchor.y() - anchor.y() / this->zoom
			};
		}

		void panBy(const QPointF& viewDelta) {
			this->pan = {
				this->pan.x() - viewDelta.x() / this->zoom,
				this->pan.y() - viewDelta.y() / this->zoom
			};
		}

		void fit(const QSizeF& contentSize, const QSizeF& viewSize) {
			if (contentSize.width() <= 0.0 || contentSize.height() <= 0.0)
				return;

			this->setZoom(static_cast<float>(std::min(viewSize.width() / contentSize.width(), viewSize.height() / contentSize.height())));

			this->pan = {
				(contentSize.width() - viewSize.width() / this->zoom) * 0.5,
				(contentSize.height() - viewSize.height() / this->zoom) * 0.5
			};
		}

		[[nodiscard]] QPointF contentToView(const QPointF& point) const {
			return {
				(point.x() - this->pan.x()) * this->zoom,
				(point.y() - this->pan.y()) * this->zoom
			};
		}

		[[nodiscard]] QPointF viewToContent(const QPointF& point) const {
			return {
				point.x() / this->zoom + this->pan.x(),
				point.y() / this->zoom + this->pan.y()
			};
		}
	};
}
