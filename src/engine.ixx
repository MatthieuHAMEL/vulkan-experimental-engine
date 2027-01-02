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
  // Commands allocation and recording
	VkCommandPool _commandPool;
	VkCommandBuffer _mainCommandBuffer;

  // Synchronization
  VkSemaphore _swapchainSemaphore;
  VkSemaphore _renderSemaphore;
	VkFence _renderFence;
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
  FrameData _frames[FRAME_OVERLAP] {};
  VkQueue _vkGraphicsQueue;
  uint32_t _vkGraphicsQueueFamily;
  FrameData& getCurFrameData() { return _frames[_frameNumber % FRAME_OVERLAP]; };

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

    Ham::print("There are {} swapchain images and {} views", _swapchainImages.size(), _swapchainImageViews.size());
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
      VK_CHECK(vkCreateCommandPool(_vkDevice, &cpInfo, /*callbacks*/nullptr, &_frames[i]._commandPool)); // (!) aborts (TODO)

      // 8.2. One command buffer associated to the command pool.
      VkCommandBufferAllocateInfo cmdAllocInfo {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = _frames[i]._commandPool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1
      };
      VK_CHECK(vkAllocateCommandBuffers(_vkDevice, &cmdAllocInfo, &_frames[i]._mainCommandBuffer));
    }


    // 9. Create synchronization objects
    /// 9.1. FENCES
    VkFenceCreateInfo fenceInfo {
      .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
      .flags = VK_FENCE_CREATE_SIGNALED_BIT // The fence starts in signaled state to facilitate the first frame.
    };

    /// 9.2. SEMAPHORES
    VkSemaphoreCreateInfo semaphoreInfo {
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
      .flags = 0
    };

    /// 9.3. Actual creation
    for (int i = 0; i < FRAME_OVERLAP; ++i)
    {
      // One fence per command buffer
      VK_CHECK(vkCreateFence(_vkDevice, &fenceInfo, nullptr, &_frames[i]._renderFence));

      // One semaphore for the swapchain and one for rendering (TODO give precisions)
      VK_CHECK(vkCreateSemaphore(_vkDevice, &semaphoreInfo, nullptr, &_frames[i]._swapchainSemaphore));
      VK_CHECK(vkCreateSemaphore(_vkDevice, &semaphoreInfo, nullptr, &_frames[i]._renderSemaphore));
    }
    
    // OK
    _isInit = true;
  }

	//shuts down the engine
	~Engine()
  {
    if (_isInit) // else leak ? would we have ended the app anyway ?
    {
      // Make sure the gpu has stopped doing its things
      vkDeviceWaitIdle(_vkDevice);
      
      for (int i = 0; i < FRAME_OVERLAP; ++i)
      {
        vkDestroyCommandPool(_vkDevice, _frames[i]._commandPool, nullptr);

        // Destroy sync objects (9)
        vkDestroyFence(_vkDevice, _frames[i]._renderFence, nullptr);
        vkDestroySemaphore(_vkDevice, _frames[i]._renderSemaphore, nullptr);
        vkDestroySemaphore(_vkDevice ,_frames[i]._swapchainSemaphore, nullptr);
      }
      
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

  //////////////
	//// DRAW ////
  //////////////
	void draw()
  {
    // D1. Wait until the GPU has finished rendering the last frame. Then reset the fence.
    // This is only a prototype; here the app would abort if the timeout is reached...
    VK_CHECK(vkWaitForFences(_vkDevice, 1, &getCurFrameData()._renderFence, true, /*1 sec*/1'000'000'000));
    VK_CHECK(vkResetFences(_vkDevice, 1, &getCurFrameData()._renderFence));


    // D2. Request image from the swapchain. It blocks if the swapchain doesn't have any useable image.
    uint32_t swapchainImgIdx;
    VK_CHECK(vkAcquireNextImageKHR(_vkDevice, _swapchain, 1'000'000'000, getCurFrameData()._swapchainSemaphore, nullptr, &swapchainImgIdx));


    // D3. Reset the command buffer for the current frame
    VkCommandBuffer cmdBuf = getCurFrameData()._mainCommandBuffer;
    VK_CHECK(vkResetCommandBuffer(cmdBuf, /*flags*/0));


    // D4. Now initialize it
    VkCommandBufferBeginInfo cmdBufBeginInfo {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT // We'll use the command buffer once (optim hint)
    };

    VK_CHECK(vkBeginCommandBuffer(cmdBuf, &cmdBufBeginInfo));


    // D5. Make the swapchain image into writeable mode before rendering.
    auto transitionImage = [this, &cmdBuf, swapchainImgIdx](VkImageLayout currentLayout, VkImageLayout newLayout)
    {
      VkImageSubresourceRange subImage {
        .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, // would be VK_IMAGE_ASPECT_DEPTH_BIT if newLayout is VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL
        .baseMipLevel = 0,
        .levelCount = VK_REMAINING_MIP_LEVELS,
        .baseArrayLayer = 0,
        .layerCount = VK_REMAINING_ARRAY_LAYERS
      };
      VkImageMemoryBarrier2 imageBarrier {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, // not optimal
        .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, // not optimal
        .dstAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT,
        .oldLayout = currentLayout, // e.g. VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = newLayout, // e.g. VK_IMAGE_LAYOUT_GENERAL,
        .image = _swapchainImages[swapchainImgIdx],
        .subresourceRange = std::move(subImage)
      };
      VkDependencyInfo depInfo {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &imageBarrier
      };

      vkCmdPipelineBarrier2(cmdBuf, &depInfo);
    };

    transitionImage(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL); // TODO err handling
    
    // D6. Make a clear-color from frame number. This will flash with a 120 frame period.
    float flash = std::abs(std::sin(_frameNumber / 120.f));
    VkClearColorValue clearValue = { { 0.0f, 0.0f, flash, 1.0f } };

    VkImageSubresourceRange subImage {
      .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
      .baseMipLevel = 0,
      .levelCount = VK_REMAINING_MIP_LEVELS,
      .baseArrayLayer = 0,
      .layerCount = VK_REMAINING_ARRAY_LAYERS
    };
    vkCmdClearColorImage(cmdBuf, _swapchainImages[swapchainImgIdx], VK_IMAGE_LAYOUT_GENERAL, &clearValue, 1, &subImage);


    // D7. Make the swapchain image into presentable mode : the only image layout that the swapchain allows for presenting to screen
    transitionImage(VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);

    
    // D8. finalize the command buffer
    VK_CHECK(vkEndCommandBuffer(cmdBuf));


    // D9. Prepare semaphores before submitting
    auto getSemaphoreSubmitInfo = [](VkPipelineStageFlags2 stageMask, VkSemaphore semaphore)
    {
      VkSemaphoreSubmitInfo semSubmitInfo {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = semaphore,
        .value = 1,
        .stageMask = stageMask
      };
      return semSubmitInfo;
    };
    VkSemaphoreSubmitInfo waitInfo = getSemaphoreSubmitInfo(VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT_KHR, getCurFrameData()._swapchainSemaphore);
    VkSemaphoreSubmitInfo signalInfo = getSemaphoreSubmitInfo(VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT, getCurFrameData()._renderSemaphore);	


    // D10. Prepare submitting
    VkCommandBufferSubmitInfo cmdBufSubmitInfo {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
      .commandBuffer = cmdBuf
    };
    
    VkSubmitInfo2 submitInfo = {
      .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
      
      .waitSemaphoreInfoCount = 1,
      .pWaitSemaphoreInfos = &waitInfo,
      
      .commandBufferInfoCount = 1,
      .pCommandBufferInfos = &cmdBufSubmitInfo,
      
      .signalSemaphoreInfoCount = 1,
      .pSignalSemaphoreInfos = &signalInfo
    };


    // D11. Submit
    VK_CHECK(vkQueueSubmit2(_vkGraphicsQueue, 1, &submitInfo, getCurFrameData()._renderFence));


    // D12. Present
    VkPresentInfoKHR presentInfo = {
      .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,

      .waitSemaphoreCount = 1,
      .pWaitSemaphores = &getCurFrameData()._renderSemaphore, // Sync: present after the rendering is done

      .swapchainCount = 1,
      .pSwapchains = &_swapchain,
      
      .pImageIndices = &swapchainImgIdx
    };

    VK_CHECK(vkQueuePresentKHR(_vkGraphicsQueue, &presentInfo));
    
    _frameNumber++;
  }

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
