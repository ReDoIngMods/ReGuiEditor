#include "Resource.hpp"

#include "../Renderer.hpp"

rend::Resource::~Resource() {
	if (this->owner_)
		this->owner_->unregisterResource(this);
}

rend::Renderer& rend::Resource::getRenderer() const {
	return this->owner_->getRenderer();
}
