module;
#include <vulkan/vulkan.h>
#include <vulkan/vk_enum_string_helper.h>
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


/// NB/ for now error handling is NOT clean (some pieces of code are throwing, some are aborting, some are returning).
//////

// A command line parameter will be used later to set this up (TODO)
#ifdef NDEBUG
constexpr bool HAM_VULKAN_USE_VALIDATION_LAYERS = true;
#else
constexpr bool HAM_VULKAN_USE_VALIDATION_LAYERS = true/*false*/;
#endif

export namespace Ham::Vk
{

void VK_CHECK(VkResult err)
{
  if (err) [[unlikely]]
  {
    Ham::print("Detected Vulkan error: {}", string_VkResult(err));
    abort();
  }
}

// I associate a command pool to a command buffer...
struct FrameData
{
	VkCommandPool _commandPool;
	VkCommandBuffer _mainCommandBuffer;
};

// Double-buffering
constexpr unsigned FRAME_OVERLAP = 2;

class Engine
{
public:
  // Window stuff
	VkExtent2D _windowExtent {1700, 900};
	struct SDL_Window* _window {nullptr};

  // Vulkan stuff
  VkInstance _vkInstance; // Vulkan library handle
  VkDebugUtilsMessengerEXT _vkLog; // Vulkan debug output handle
  VkPhysicalDevice _chosenGPU; // GPU chosen as the default device
  VkDevice _vkDevice;
  VkSurfaceKHR _vkSurface; // Vulkan window surface

  // Swapchain == bridge between the renderer and the screen
  VkSwapchainKHR _swapchain;
  VkFormat _swapchainImageFormat;
  std::vector<VkImage> _swapchainImages;
	std::vector<VkImageView> _swapchainImageViews;
	VkExtent2D _swapchainExtent;

  // Frame information
	int _frameNumber {0};
  FrameData _vkFrames[FRAME_OVERLAP] {};
  VkQueue _vkGraphicsQueue;
  uint32_t _vkGraphicsQueueFamily;
  FrameData& get_current_frame() { return _vkFrames[_frameNumber % FRAME_OVERLAP]; };

  /// ...
	bool _isInit {false};
  bool _stopRendering {false};

	void init()
  {
    // 1. Init the SDL and create a window
    SDL_Init(SDL_INIT_VIDEO);
    _window = SDL_CreateWindow("HAM_VK_ENGINE", _windowExtent.width, _windowExtent.height, SDL_WINDOW_VULKAN);

    
    // 2. Init VULKAN : get a VkInstance
    vkb::InstanceBuilder vkBuilder;
    auto builderInst = vkBuilder.set_app_name("HAMGRAPH")
      .request_validation_layers(HAM_VULKAN_USE_VALIDATION_LAYERS)
      .use_default_debug_messenger()
      .require_api_version(1, 3, 0)
      .build();

    if (!builderInst) [[unlikely]]
    {
      Ham::print("(!) Could not initialize Vulkan\n");
      return;
    }
    
    Ham::print("Init Vulkan OK\n");
    _vkInstance = builderInst->instance;
    _vkLog = builderInst->debug_messenger;

    
    // 3. Attach the vulkan instance to the SDL window to get a surface
    bool sdlRet = SDL_Vulkan_CreateSurface(_window, _vkInstance, nullptr, &_vkSurface);
    if (!sdlRet) [[unlikely]]
    {
      Ham::print("(!) SDL_Vulkan_CreateSurface FAILED msg=<{}>\n", SDL_GetError());
      return;
    }

    
    // 4. Select a physical GPU using VkBootstrap
    VkPhysicalDeviceVulkan13Features features{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
    features.dynamicRendering = true;
    features.synchronization2 = true;

    VkPhysicalDeviceVulkan12Features features12{ .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    features12.bufferDeviceAddress = true;
    features12.descriptorIndexing = true;

    // Use vkbootstrap to select a gpu. 
    // We want a gpu that can write to the SDL surface and supports vulkan 1.3 with the correct features
    vkb::PhysicalDeviceSelector selector {*builderInst};
    vkb::PhysicalDevice physicalDevice = selector
      .set_minimum_version(1, 3)
      .set_required_features_13(features)
      .set_required_features_12(features12)
      .set_surface(_vkSurface)
      .select()
      .value(); // (!) throws


    // 5. Get a VkDevice (logical device) from the physical device.
    // Create the final vulkan device
    vkb::DeviceBuilder deviceBuilder {physicalDevice};
    vkb::Device vkbDevice = deviceBuilder.build().value(); // (!) throws

    _vkDevice = vkbDevice.device;
    _chosenGPU = physicalDevice.physical_device;


    // 6. Init the swapchain
    vkb::SwapchainBuilder swapchainBuilder {_chosenGPU, _vkDevice, _vkSurface};
    _swapchainImageFormat = VK_FORMAT_B8G8R8A8_UNORM;

    vkb::Swapchain vkbSwapchain = swapchainBuilder
      //.use_default_format_selection()
      .set_desired_format(VkSurfaceFormatKHR{.format = _swapchainImageFormat, .colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR})
      //use vsync present mode
      .set_desired_present_mode(VK_PRESENT_MODE_FIFO_KHR)
      .set_desired_extent(_windowExtent.width, _windowExtent.height)
      .add_image_usage_flags(VK_IMAGE_USAGE_TRANSFER_DST_BIT)
      .build()
      .value(); // (!)

    _swapchainExtent = vkbSwapchain.extent;
    //store swapchain and its related images
    _swapchain = vkbSwapchain.swapchain;
    _swapchainImages = vkbSwapchain.get_images().value();
    _swapchainImageViews = vkbSwapchain.get_image_views().value();

    
    // 7. Get a VkQueue able to do graphics (from the chosen device)
    _vkGraphicsQueue = vkbDevice.get_queue(vkb::QueueType::graphics).value();
    _vkGraphicsQueueFamily = vkbDevice.get_queue_index(vkb::QueueType::graphics).value();
    

    // 8. Create the command structures
    /// 8.1. One command pool for every frame buffer (double buffering == 2 command pools)
    VkCommandPoolCreateInfo cpInfo {
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
      .queueFamilyIndex = _vkGraphicsQueueFamily
    };

    for (int i = 0; i < FRAME_OVERLAP; ++i)
    {
      VK_CHECK(vkCreateCommandPool(_vkDevice, &cpInfo, /*callbacks*/nullptr, &_vkFrames[i]._commandPool)); // (!) aborts (TODO)

      // 8.2. One command buffer associated to the command pool.
      VkCommandBufferAllocateInfo cmdAllocInfo {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = _vkFrames[i]._commandPool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1
      };
      VK_CHECK(vkAllocateCommandBuffers(_vkDevice, &cmdAllocInfo, &_vkFrames[i]._mainCommandBuffer));
    }

    
    // OK
    _isInit = true;
  }

	//shuts down the engine
	~Engine()
  {
    if (_isInit) // else leak ? would we have ended the app anyways ?
    {
      // Make sure the gpu has stopped doing its things
      vkDeviceWaitIdle(_vkDevice);
      
      for (int i = 0; i < FRAME_OVERLAP; ++i)
        vkDestroyCommandPool(_vkDevice, _vkFrames[i]._commandPool, nullptr);
      
      vkDestroySwapchainKHR(_vkDevice, _swapchain, nullptr);
      
      // destroy swapchain resources
      for (int i = 0; i < _swapchainImageViews.size(); ++i)
        vkDestroyImageView(_vkDevice, _swapchainImageViews[i], nullptr);

      vkDestroySurfaceKHR(_vkInstance, _vkSurface, nullptr);
      vkDestroyDevice(_vkDevice, nullptr);

      vkb::destroy_debug_utils_messenger(_vkInstance, _vkLog);
      vkDestroyInstance(_vkInstance, nullptr);
    
      SDL_DestroyWindow(_window);
    }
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
