#pragma once
#include <QtCore/QSize>

#include <Render/ResourceManager.hpp>

class QWidget;

namespace ui {
	// The Direct3D swap chain of a native window: made once the window has a size, resized with it.
	class PresentSurface {
		QWidget& widget_;
		rend::ResourceManager& resources_;

		rend::SwapChainHandle swapChain_;
		QSize size_;

		[[nodiscard]] QSize getPhysicalSize() const;
	public:
		PresentSurface(QWidget& widget, rend::ResourceManager& resources) : widget_(widget), resources_(resources) {}

		// The swap chain at the size of the window, or null while there is none.
		[[nodiscard]] rend::SwapChain* acquire();

		// The window's native handle changed or went away, and the swap chain belonged to it.
		void release();
	};
}
