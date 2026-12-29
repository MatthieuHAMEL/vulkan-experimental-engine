module;
#include <vulkan/vulkan.h>
//#include <SDL.h>
//#include <SDL3/SDL_init.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
//#include <SDL_vulkan.h>

// initialization boilerplate
#include "VkBootstrap.h"

export module ham_vk_engine;

import fmt;
import hamfmt;
import std;
using namespace std;

// A command line parameter will be used later to set this up (TODO)
#ifdef NDEBUG
constexpr bool HAM_VULKAN_USE_VALIDATION_LAYERS = true;
#else
constexpr bool HAM_VULKAN_USE_VALIDATION_LAYERS = true/*false*/;
#endif

export namespace Ham::Vk
{
class Engine
{
public:
  // Window stuff
	VkExtent2D _windowExtent {1700, 900};
	struct SDL_Window* _window {nullptr};

  // Vulkan stuff
  VkInstance _vkInstance; // Vulkan library handle
  VkDebugUtilsMessengerEXT _vkLog;// Vulkan debug output handle
  VkPhysicalDevice _chosenGPU;// GPU chosen as the default device
  VkDevice _device;
  VkSurfaceKHR _surface;// Vulkan window surface

  /// ...
	int _frameNumber {0};
	bool _isInit {false};
  bool _stopRendering {false};

	void init()
  {
    // 1. Init the SDL and create a window
    SDL_Init(SDL_INIT_VIDEO);
    _window = SDL_CreateWindow("HAM_VK_ENGINE", _windowExtent.width, _windowExtent.height, SDL_WINDOW_VULKAN);

    // 2. Init VULKAN
    vkb::InstanceBuilder vkBuilder;
    auto ret = vkBuilder.set_app_name("HAMGRAPH")
      .request_validation_layers(HAM_VULKAN_USE_VALIDATION_LAYERS)
      .use_default_debug_messenger()
      .require_api_version(1, 3, 0)
      .build();

    if (!ret) [[unlikely]]
    {
      Ham::print("(!) Could not initialize Vulkan\n");
      return;
    }
    
    Ham::print("Init Vulkan OK\n");
    _vkInstance = ret->instance;
    _vkLog = ret->debug_messenger;
    
    // OK
    _isInit = true;
  }

	//shuts down the engine
	~Engine()
  {
    if (_isInit)
      SDL_DestroyWindow(_window);
  }

	//draw loop
	void draw() { /* TODO */ }

	// Run main loop
	void run()
  {
    Ham::print("RUN: {}\n", 42);
    
    SDL_Event e;
    bool done = false;
    
    while (!done)
    {
      // Event loop
      while (SDL_PollEvent(&e))
      {
        // Close the window when user alt-f4s or clicks the X button
        switch (e.type)
        {
        case SDL_EVENT_QUIT:
          done = true;
          break;
        case SDL_EVENT_WINDOW_MINIMIZED:
          _stopRendering = true;
          break;
        case SDL_EVENT_WINDOW_RESTORED:
          _stopRendering = false;
          break;
        default: break;
        }
      }

      // Avoid endless spinning if there is no rendering
      if (_stopRendering) [[unlikely]]
      {
        this_thread::sleep_for(100ms);
        continue;
      }
      
      draw();
    }
  }
};

}
