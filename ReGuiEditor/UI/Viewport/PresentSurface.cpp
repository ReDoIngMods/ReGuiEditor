#include "PresentSurface.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <QtWidgets/QWidget>

#include <cmath>

QSize ui::PresentSurface::getPhysicalSize() const {
	const qreal dpr = this->widget_.devicePixelRatioF();
	return QSize(static_cast<int>(std::lround(this->widget_.width() * dpr)), static_cast<int>(std::lround(this->widget_.height() * dpr)));
}

rend::SwapChain* ui::PresentSurface::acquire() {
	const QSize physicalSize = this->getPhysicalSize();
	if (physicalSize.width() <= 0 || physicalSize.height() <= 0)
		return this->swapChain_.get();

	if (!this->swapChain_) {
		// Asking for the id creates the native window, which sends WinIdChange; read it before the swap chain exists.
		void* window = reinterpret_cast<void*>(this->widget_.winId());

		this->swapChain_ = this->resources_.createSwapChain(window);
		if (!this->swapChain_) {
			LOG_ERROR(CATEGORY_UI, "Failed to create a swap chain.");
			return nullptr;
		}

		this->size_ = QSize();
	}

	if (physicalSize != this->size_) {
		if (!this->swapChain_->resize(static_cast<UINT>(physicalSize.width()), static_cast<UINT>(physicalSize.height()))) {
			LOG_ERROR(CATEGORY_UI, "Failed to resize a swap chain to {}x{}.", physicalSize.width(), physicalSize.height());

			this->swapChain_.reset();
			return nullptr;
		}

		this->size_ = physicalSize;
	}

	return this->swapChain_.get();
}

void ui::PresentSurface::release() {
	this->swapChain_.reset();
	this->size_ = QSize();
}
