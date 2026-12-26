#include "MyGuiRenderManager.hpp"

#include "MyGuiTexture.hpp"
#include "MyGuiTextureCacheEntry.hpp"
#include "MyGuiVertexBuffer.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

#include <Render/Common/CullingMode.hpp>
#include <Render/Common/Format.hpp>
#include <Render/Common/PrimitiveTopology.hpp>
#include <Render/Common/RefCounter.hpp>
#include <Render/Common/SamplerAddressMode.hpp>
#include <Render/Common/Viewport.hpp>

#include <Render/ResourceManager.hpp>

#include <Render/Resources/PipelineContext.hpp>
#include <Render/Resources/RenderView.hpp>

#include <Render/Resources/DepthStencilState.hpp>
#include <Render/Resources/RasterizerState.hpp>

#include <Render/Resources/Shaders/InputLayout.hpp>
#include <Render/Resources/Shaders/PixelShader.hpp>
#include <Render/Resources/Shaders/VertexShader.hpp>

#include <MyGui/MyGUI_ILayer.h>
#include <MyGui/MyGUI_DataManager.h>
#include <MyGui/MyGUI_Gui.h>
#include <MyGui/MyGUI_ITexture.h>
#include <MyGui/MyGUI_IVertexBuffer.h>
#include <MyGui/MyGUI_RenderFormat.h>
#include <MyGui/MyGUI_Timer.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

rend::RefCountPtr<rend::InputLayout> gamegui::MyGuiRenderManager::createGuiInputLayout(rend::ResourceManager& resourceManager, const rend::RefCountPtr<rend::VertexShader>& vertexShader, bool textured) {
	rend::InputLayoutDesc desc;
	desc.addElement("POSITION", 0, rend::Format::RGB32_FLOAT);
	desc.addElement("COLOR", 0, rend::Format::RGBA8_UNORM);

	if (textured)
		desc.addElement("TEXCOORD", 0, rend::Format::RG32_FLOAT);

	return resourceManager.createInputLayout(desc, vertexShader);
}

bool gamegui::MyGuiRenderManager::initialise() {
	this->vertexFormat = MyGUI::VertexColourType::ColourABGR;

	this->setViewSize(1920, 1080);

	rend::ResourceManager& resourceManager = this->renderer_.getResourceManager();
	this->samplerState_ = resourceManager.createLinearSamplerState(rend::SamplerAddressMode::Wrap);
	if (!this->samplerState_) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderManager::initialise: Failed to create sampler state.");
		return false;
	}
	this->samplerState_->setDebugName("MyGUI::SamplerState");

	this->blendState_ = resourceManager.createDefaultBlendState();
	if (!this->blendState_) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderManager::initialise: Failed to create default blend state.");
		return false;
	}
	this->blendState_->setDebugName("MyGUI::BlendState");

	rend::BlendDesc additiveDesc;
	for (rend::BlendDesc::RenderTargetBlendDesc& renderTarget : additiveDesc.renderTargets) {
		renderTarget.blendEnable = true;

		renderTarget.srcBlend = rend::BlendMode::SrcAlpha;
		renderTarget.destBlend = rend::BlendMode::One;
		renderTarget.blendOperand = rend::BlendOperand::Add;

		renderTarget.srcAlphaBlend = rend::BlendMode::One;
		renderTarget.destAlphaBlend = rend::BlendMode::InvSrcAlpha;
		renderTarget.alphaBlendOperand = rend::BlendOperand::Add;

		renderTarget.renderTargetWriteMask = rend::ColorWriteMask::All;
	}

	this->additiveBlendState_ = resourceManager.createBlendState(additiveDesc);
	if (!this->additiveBlendState_) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderManager::initialise: Failed to create additive blend state.");
		return false;
	}
	this->additiveBlendState_->setDebugName("MyGUI::AdditiveBlendState");

	rend::RasterizerDesc rasterizerDesc;
	rasterizerDesc.cullMode = rend::CullingMode::None;
	rasterizerDesc.depthClip = false;

	this->rasterizerState_ = resourceManager.createRasterizerState(rasterizerDesc);
	if (!this->rasterizerState_) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderManager::initialise: Failed to create rasterizer state.");
		return false;
	}
	this->rasterizerState_->setDebugName("MyGUI::RasterizerState");

	rend::DepthStencilDesc depthStencilDesc;
	depthStencilDesc.depthEnable = false;
	depthStencilDesc.depthWriteMask = false;

	this->depthStencilState_ = resourceManager.createDepthStencilState(depthStencilDesc);
	if (!this->depthStencilState_) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderManager::initialise: Failed to create depth stencil state.");
		return false;
	}
	this->depthStencilState_->setDebugName("MyGUI::DepthStencilState");

	this->pipelineContext_ = resourceManager.createPipelineContext();
	if (!this->pipelineContext_) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderManager::initialise: Failed to create pipeline context.");
		return false;
	}
	this->pipelineContext_->setDebugName("MyGUI::PipelineContext");

	this->shaderPlain.vertexShader = resourceManager.createShader<rend::VertexShader>("$RGE_DATA/Shaders/gui_mygui.hlsl", "vsMain");
	this->shaderPlain.pixelShader = resourceManager.createShader<rend::PixelShader>("$RGE_DATA/Shaders/gui_mygui.hlsl", "psMain");
	this->shaderPlain.inputLayout = createGuiInputLayout(resourceManager, this->shaderPlain.vertexShader, false);
	if (!this->shaderPlain.isValid()) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderManager::initialise: Failed to create shader for untextured geometry.");
		return false;
	}
	this->shaderPlain.vertexShader->setDebugName("MyGUI::VertexShader (Plain)");
	this->shaderPlain.pixelShader->setDebugName("MyGUI::PixelShader (Plain)");
	this->shaderPlain.inputLayout->setDebugName("MyGUI::InputLayout (Plain)");

	this->shaderTextured.vertexShader = resourceManager.createShader<rend::VertexShader>("$RGE_DATA/Shaders/gui_mygui.hlsl", "vsMain", { "TEXTURED" });
	this->shaderTextured.pixelShader = resourceManager.createShader<rend::PixelShader>("$RGE_DATA/Shaders/gui_mygui.hlsl", "psMain", { "TEXTURED" });
	this->shaderTextured.inputLayout = createGuiInputLayout(resourceManager, this->shaderTextured.vertexShader, true);
	if (!this->shaderTextured.isValid()) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderManager::initialise: Failed to create shader for textured geometry.");
		return false;
	}
	this->shaderTextured.vertexShader->setDebugName("MyGUI::VertexShader (Textured)");
	this->shaderTextured.pixelShader->setDebugName("MyGUI::PixelShader (Textured)");
	this->shaderTextured.inputLayout->setDebugName("MyGUI::InputLayout (Textured)");

	return true;
}

gamegui::MyGuiRenderManager::~MyGuiRenderManager() {
	this->stopWarming();
}

void gamegui::MyGuiRenderManager::stopWarming() {
	{
		std::lock_guard lock(this->warmMutex_);
		this->warmStop_ = true;
		this->warmQueue_.clear();
		this->warmReady_.clear();
		this->warmReadyOrder_.clear();
	}

	this->warmWake_.notify_all();
	for (std::thread& thread : this->warmThreads_)
		thread.join();

	this->warmThreads_.clear();

	// A later initialise() starts them again when something is asked for.
	std::lock_guard lock(this->warmMutex_);
	this->warmStop_ = false;
	this->warmRequested_.clear();
}

void gamegui::MyGuiRenderManager::warmLoop() {
	while (true) {
		WarmTask task;
		{
			std::unique_lock lock(this->warmMutex_);
			this->warmWake_.wait(lock, [this]() -> bool { return this->warmStop_ || !this->warmQueue_.empty(); });
			if (this->warmStop_)
				return;

			task = std::move(this->warmQueue_.front());
			this->warmQueue_.pop_front();
		}

		auto entry = std::make_shared<TextureCacheEntry>();
		if (!MyGuiTexture::prepare(this->cache_, this->fileSystem_, task.path, *entry)) {
			LOG_WARNING(CATEGORY_GUI, "Could not put '{}' into the texture cache ahead of time.", task.path);
			continue;
		}

		if (!task.keep)
			continue;

		std::lock_guard lock(this->warmMutex_);
		if (this->warmStop_)
			return;

		if (this->warmReady_.insert_or_assign(task.path, std::move(entry)).second)
			this->warmReadyOrder_.push_back(task.path);

		while (this->warmReadyOrder_.size() > READY_LIMIT) {
			this->warmReady_.erase(this->warmReadyOrder_.front());
			this->warmReadyOrder_.pop_front();
		}
	}
}

void gamegui::MyGuiRenderManager::warmTexture(const std::string& filename, bool keep) {
	if (this->textures.contains(filename))
		return;

	// The path is looked up here, on the thread that owns the data manager.
	const std::string path = MyGUI::DataManager::getInstance().getDataPath(filename);
	if (path.empty())
		return;

	std::lock_guard lock(this->warmMutex_);
	int& state = this->warmRequested_[filename];
	const int wanted = keep ? 2 : 1;
	if (this->warmStop_ || state >= wanted)
		return;

	state = wanted;
	if (this->warmThreads_.empty()) {
		for (size_t index = 0; index < WARM_THREADS; ++index)
			this->warmThreads_.emplace_back([this]() -> void { this->warmLoop(); });
	}

	// What is about to be shown goes before what is only wanted soon, and keeps its order among its own.
	const auto firstFar = std::find_if(this->warmQueue_.begin(), this->warmQueue_.end(), [](const WarmTask& other) -> bool { return !other.keep; });
	this->warmQueue_.insert(keep ? firstFar : this->warmQueue_.end(), { path, keep });
	this->warmWake_.notify_one();
}

bool gamegui::MyGuiRenderManager::takeWarmed(const std::string& sourcePath, TextureCacheEntry& entry) {
	std::shared_ptr<TextureCacheEntry> found;
	{
		std::lock_guard lock(this->warmMutex_);
		const auto iterator = this->warmReady_.find(sourcePath);
		if (iterator == this->warmReady_.end())
			return false;

		found = std::move(iterator->second);
		this->warmReady_.erase(iterator);
		std::erase(this->warmReadyOrder_, sourcePath);
	}

	entry = std::move(*found);
	return true;
}

void gamegui::MyGuiRenderManager::shutdown() {
	this->stopWarming();
	this->destroyAllResources();

	this->registeredShaders_.clear();
	this->shaderTextured.reset();
	this->shaderPlain.reset();

	this->pipelineContext_.reset();
	this->renderView_.reset();

	this->depthStencilState_.reset();
	this->rasterizerState_.reset();
	this->blendState_.reset();
	this->additiveBlendState_.reset();
	this->samplerState_.reset();
}

MyGUI::ITexture* gamegui::MyGuiRenderManager::createTexture(const std::string& _name) {
	auto iterator = this->textures.find(_name);
	if (iterator != this->textures.end()) {
		LOG_WARNING(CATEGORY_GUI, "MyGuiRenderManager::createTexture: Texture with name '{}' already exists. Returning existing texture.", _name.c_str());
		return iterator->second.get();
	}

	return this->textures.emplace(_name, std::make_unique<MyGuiTexture>(_name, *this)).first->second.get();
}

void gamegui::MyGuiRenderManager::destroyTexture(MyGUI::ITexture* _texture) {
	if (!_texture) {
		LOG_WARNING(CATEGORY_GUI, "MyGuiRenderManager::destroyTexture: Attempted to destroy a null texture.");
		return;
	}

	auto iterator = this->textures.find(_texture->getName());
	if (iterator == this->textures.end()) {
		LOG_WARNING(CATEGORY_GUI, "MyGuiRenderManager::destroyTexture: Texture with name '{}' not found in manager.", _texture->getName().c_str());
		return;
	}

	this->textures.erase(iterator);
}

MyGUI::ITexture* gamegui::MyGuiRenderManager::getTexture(const std::string& _name) {
	auto iterator = this->textures.find(_name);
	if (iterator != this->textures.end())
		return iterator->second.get();

	return nullptr;
}

void gamegui::MyGuiRenderManager::registerShader(const std::string& _shaderName, const std::string& _vertexProgramFile, const std::string& _fragmentProgramFile) {
	rend::ResourceManager& resourceManager = this->renderer_.getResourceManager();

	MyGuiRenderManager::Shader shader;
	shader.vertexShader = resourceManager.createShader<rend::VertexShader>(_vertexProgramFile, "vsMain");
	shader.pixelShader = resourceManager.createShader<rend::PixelShader>(_fragmentProgramFile, "psMain");
	shader.inputLayout = createGuiInputLayout(resourceManager, shader.vertexShader, true);

	if (!shader.isValid()) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderManager::registerShader: Failed to create shader '{}' ({}, {}).", _shaderName.c_str(), _vertexProgramFile.c_str(), _fragmentProgramFile.c_str());
		return;
	}

	shader.vertexShader->setDebugName("MyGUI::VertexShader ({})", _shaderName);
	shader.pixelShader->setDebugName("MyGUI::PixelShader ({})", _shaderName);
	shader.inputLayout->setDebugName("MyGUI::InputLayout ({})", _shaderName);

	if (_shaderName == "Default")
		this->shaderTextured = std::move(shader);
	else
		this->registeredShaders_[_shaderName] = std::move(shader);
}

const gamegui::MyGuiRenderManager::Shader& gamegui::MyGuiRenderManager::getTexturedShader(const MyGuiTexture& texture) const {
	const std::string& shaderName = texture.getShaderName();
	if (shaderName.empty())
		return this->shaderTextured;

	const auto iterator = this->registeredShaders_.find(shaderName);
	return iterator != this->registeredShaders_.end() ? iterator->second : this->shaderTextured;
}

void gamegui::MyGuiRenderManager::begin() {
	if (!this->renderView_) {
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderManager::begin: No render view set.");
		return;
	}

	if (!this->pipelineContext_->begin())
		return;

	this->isActive_ = true;
	this->setupContext(*this->pipelineContext_, this->renderView_, static_cast<float>(this->viewSize.width), static_cast<float>(this->viewSize.height));
}

void gamegui::MyGuiRenderManager::end() {
	if (!this->isActive_)
		return;

	this->isActive_ = false;

	if (!this->pipelineContext_->end())
		LOG_ERROR(CATEGORY_GUI, "MyGuiRenderManager::end: Failed to end pipeline context.");
}

void gamegui::MyGuiRenderManager::setupContext(rend::PipelineContext& context, rend::RenderView* renderView, float width, float height) {
	context.setRenderViews(renderView);

	rend::Viewport viewport;
	viewport.width = width;
	viewport.height = height;

	context.setViewports(viewport);

	context.setBlendState(this->blendState_);
	this->isAdditiveBound_ = false;
	context.setRasterizerState(this->rasterizerState_);
	context.setDepthStencilState(this->depthStencilState_);
	context.setPrimitiveTopology(rend::PrimitiveTopology::TriangleList);
}

void gamegui::MyGuiRenderManager::doRender(MyGUI::IVertexBuffer* _buffer, MyGUI::ITexture* _texture, size_t _count) {
	if (this->isActive_)
		this->drawBatch(*this->pipelineContext_, _buffer, _texture, _count);
}

void gamegui::MyGuiRenderManager::drawBatch(rend::PipelineContext& context, MyGUI::IVertexBuffer* _buffer, MyGUI::ITexture* _texture, size_t _count) {
	if (!_buffer || _count == 0)
		return;

	const MyGuiVertexBuffer* buffer = static_cast<MyGuiVertexBuffer*>(_buffer);
	if (!buffer->getBuffer())
		return;

	MyGuiTexture* texture = static_cast<MyGuiTexture*>(_texture);
	const bool isTextured = texture && texture->getTexture();

	const bool isAdditive = isTextured && this->additiveTextures_.contains(texture->getName());
	if (isAdditive != this->isAdditiveBound_) {
		context.setBlendState(isAdditive ? this->additiveBlendState_ : this->blendState_);
		this->isAdditiveBound_ = isAdditive;
	}

	const MyGuiRenderManager::Shader& shader = isTextured ? this->getTexturedShader(*texture) : this->shaderPlain;
	context.setInputLayout(shader.inputLayout);
	context.setVertexShader(shader.vertexShader);
	context.setPixelShader(shader.pixelShader);

	if (isTextured) {
		context.setShaderResourceViews<rend::ShaderStage::Pixel>(texture->getTexture());
		context.setSamplerStates<rend::ShaderStage::Pixel>(this->samplerState_);
	} else {
		context.clearShaderResourceViews<rend::ShaderStage::Pixel>();
		context.clearSamplerStates<rend::ShaderStage::Pixel>();
	}

	context.setVertexBuffers(buffer->getBuffer().get());
	context.draw(static_cast<uint32_t>(_count), 0);
}

void gamegui::MyGuiRenderManager::destroyAllResources() {
	this->textures.clear();
}

void gamegui::MyGuiRenderManager::drawOneFrame() {
	MyGUI::Gui* gui = MyGUI::Gui::getInstancePtr();
	if (!gui) {
		LOG_WARNING(CATEGORY_GUI, "MyGuiRenderManager::drawOneFrame: Failed to get GUI instance.");
		return;
	}

	uint32_t currentTime = this->timer_.getMilliseconds();
	uint32_t deltaTime = currentTime - this->lastTime_;

	this->onFrameEvent(static_cast<float>(deltaTime) / 1000.0f);
	this->lastTime_ = currentTime;

	this->begin();
	if (this->isActive_)
		this->onRenderToTarget(this, this->needsUpdate_);
	this->end();

	this->needsUpdate_ = false;
}

void gamegui::MyGuiRenderManager::renderLayer(rend::RenderView* view, MyGUI::ILayer* layer) {
	const rend::RefCountPtr<rend::RenderView> previous = this->renderView_;
	this->renderView_ = view;

	this->begin();
	if (this->isActive_)
		layer->renderToTarget(this, true);
	this->end();

	this->renderView_ = previous;
}

void gamegui::MyGuiRenderManager::setViewSize(int _width, int _height) {
	_width = std::max(1, _width);
	_height = std::max(1, _height);

	this->viewSize.set(_width, _height);

	this->info.maximumDepth = 0.0f;
	this->info.hOffset = 0.0f;
	this->info.vOffset = 0.0f;
	this->info.aspectCoef = static_cast<float>(_height) / static_cast<float>(_width);
	this->info.pixScaleX = 1.0f / static_cast<float>(_width);
	this->info.pixScaleY = 1.0f / static_cast<float>(_height);

	this->onResizeView(this->viewSize);

	this->needsUpdate_ = true;
}
