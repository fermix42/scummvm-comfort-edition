#define FORBIDDEN_SYMBOL_EXCEPTION_abort

#define USE_NULL_DRIVER 1
#define NULL_DRIVER_USE_FOR_TEST 1
#include "null_osystem.h"
#include "../backends/platform/null/null.cpp"
#ifdef USE_CLOUD
#undef USE_CLOUD
#endif
#include "../backends/saves/savefile.cpp"
#include "backends/saves/default/default-saves.h"
#include "backends/graphics/null/null-graphics.h"
#include "backends/timer/default/default-timer.h"
#include "audio/mixer_intern.h"
#include "backends/mixer/mixer.h"

class GraphicsAcceptanceSystem : public OSystem_NULL {
public:
	GraphicsAcceptanceSystem() : OSystem_NULL(true) {}
	void initBackend() override {
		OSystem_NULL::initBackend();
		_graphicsManager = new NullGraphicsManager();
		_graphicsManager->initSize(320, 200);
		_timerManager = new DefaultTimerManager();
	}
};

void Common::install_null_g_system_for_graphics_tests() {
	g_system = new GraphicsAcceptanceSystem();
	g_system->initBackend();
}

class AcceptanceMixerManager : public MixerManager {
public:
	void init() override { _mixer = new Audio::MixerImpl(44100, true, 1024); _mixer->setReady(true); }
	void suspendAudio() override {}
	int resumeAudio() override { return 0; }
};

class AudioAcceptanceSystem : public OSystem_NULL {
public:
	AudioAcceptanceSystem() : OSystem_NULL(true) {
		_mixerManager = new AcceptanceMixerManager();
	}
	void initBackend() override { OSystem_NULL::initBackend(); _mixerManager->init(); }
};

void Common::install_null_g_system_with_audio() {
	g_system = new AudioAcceptanceSystem();
	g_system->initBackend();
}

class AcceptanceSaveSystem : public OSystem_NULL {
public:
	AcceptanceSaveSystem() : OSystem_NULL(true) {
		_savefileManager = new DefaultSaveFileManager();
	}
};

void Common::install_null_g_system_with_saves() {
	g_system = new AcceptanceSaveSystem();
	g_system->initBackend();
}

//#define DISPLAY_ERROR_MESSAGES

void Common::install_null_g_system() {
#ifdef DISPLAY_ERROR_MESSAGES
	const bool silenceLogs = false;
#else
	const bool silenceLogs = true;
#endif

	g_system = OSystem_NULL_create(silenceLogs);
	g_system->initBackend();
}

void Common::uninstall_null_g_system() {
	g_system->destroy();
	g_system = nullptr;
}

void OSystem_NULL::quit() {
	abort();
}

bool BaseBackend::setScaler(const char *name, int factor) {
	return false;
}

void BaseBackend::displayMessageOnOSD(const Common::U32String &msg) {
}

void BaseBackend::initBackend() {
	OSystem::initBackend();
}

void BaseBackend::fillScreen(uint32 col) {
}

void BaseBackend::fillScreen(const Common::Rect &r, uint32 col) {
}
