// CTR host services: PTM, IR, NDM, CFG, Y2R and APT application sessions.
#include "oot3d_native_a32_ctr_host_internal.h"

namespace Oot3dNativeGame {

NativeA32HostResult NativeA32CtrHostServices::HandlePtmRequest(
    oot3d::recomp::a32::GuestState& state, NativeA32Memory& memory,
    uint32_t commandBuffer, NativeA32CtrSvcEvent event) {
    // Each hour has a u16 step count. The Switch has no 3DS pedometer history.
    uint32_t hours = 0, descriptor = 0, address = 0;
    if (event.Detail == kPtmGetStepHistoryRequest &&
        memory.Read32(commandBuffer + 4U, &hours) &&
        memory.Read32(commandBuffer + 16U, &descriptor) &&
        memory.Read32(commandBuffer + 20U, &address) &&
        (descriptor & 0xFU) == 0xCU && (descriptor >> 4U) == uint64_t{hours} * 2U &&
        memory.IsWritable(commandBuffer, 16U) &&
        (hours == 0U || memory.Fill(address, hours * 2U, 0U)) &&
        memory.Write32(commandBuffer, kPtmGetStepHistoryResponse) &&
        memory.Write32(commandBuffer + 4U, kResultSuccess) &&
        memory.Write32(commandBuffer + 8U, descriptor) &&
        memory.Write32(commandBuffer + 12U, address)) {
        state.r[0] = kResultSuccess;
        event.Name += ":GetStepHistory";
        event.Detail = hours;
        event.Handled = true;
        mSvcEvents.push_back(std::move(event));
        return {NativeA32HostAction::Resume};
    }
    mSvcEvents.push_back(std::move(event));
    return {NativeA32HostAction::Wait};
}

NativeA32HostResult NativeA32CtrHostServices::HandleIrRequest(
    oot3d::recomp::a32::GuestState& state, NativeA32Memory& memory,
    uint32_t commandBuffer, NativeA32CtrSvcEvent event) {
    // MM3D handles this IR result by releasing its buffer and continuing
    // without the accessory. No receive events or packets are fabricated.
    uint32_t size = 0, receive = 0, send = 0, descriptor = 0, handle = 0;
    if (event.Detail == kIrInitializeSharedRequest &&
        memory.Read32(commandBuffer + 4U, &size) &&
        memory.Read32(commandBuffer + 8U, &receive) &&
        memory.Read32(commandBuffer + 16U, &send) &&
        memory.Read32(commandBuffer + 28U, &descriptor) && descriptor == 0U &&
        memory.Read32(commandBuffer + 32U, &handle) &&
        uint64_t{receive} + send + 0x30U <= size) {
        const auto* block = LookupHandle(handle);
        if (block && block->Object->Type == "shared_memory:application" &&
            block->Object->FileSize >= size &&
            memory.Write32(commandBuffer, kIrInitializeSharedResponse) &&
            memory.Write32(commandBuffer + 4U, kIrUnavailable)) {
            state.r[0] = kResultSuccess;
            event.Name += ":InitializeIrnopShared:Unavailable";
            event.Detail = kIrUnavailable;
            event.Handled = true;
            mSvcEvents.push_back(std::move(event));
            return {NativeA32HostAction::Resume};
        }
    }
    mSvcEvents.push_back(std::move(event));
    return {NativeA32HostAction::Wait};
}

// SendSyncRequest on a client session of ndm:u.
NativeA32HostResult NativeA32CtrHostServices::HandleNdmRequest(
    oot3d::recomp::a32::GuestState& state, NativeA32Memory& memory,
    NativeA32HostContext& context, const std::optional<std::string>& sessionType,
    uint32_t commandBuffer, NativeA32CtrSvcEvent event) {
    if (event.Detail == kNdmSuspendDaemonsRequest) {
        uint32_t daemonMask = 0;
        if (memory.Read32(commandBuffer + 4U, &daemonMask) &&
            memory.Write32(commandBuffer, kNdmSuspendDaemonsResponse) &&
            memory.Write32(commandBuffer + 4U, kResultSuccess)) {
            mNdmSuspendedDaemons |= daemonMask & 0xFU;
            state.r[0] = kResultSuccess;
            event.Name += ":SuspendDaemons";
            event.Detail = daemonMask & 0xFU;
            event.Handled = true;
            mSvcEvents.push_back(std::move(event));
            return {NativeA32HostAction::Resume};
        }
    }
    if (event.Detail == kNdmResumeDaemonsRequest) {
        uint32_t daemonMask = 0;
        if (memory.Read32(commandBuffer + 4U, &daemonMask) &&
            memory.Write32(commandBuffer, kNdmResumeDaemonsResponse) &&
            memory.Write32(commandBuffer + 4U, kResultSuccess)) {
            mNdmSuspendedDaemons &= ~(daemonMask & 0xFU);
            state.r[0] = kResultSuccess;
            event.Name += ":ResumeDaemons";
            event.Detail = daemonMask & 0xFU;
            event.Handled = true;
            mSvcEvents.push_back(std::move(event));
            return {NativeA32HostAction::Resume};
        }
    }
    if (event.Detail == kNdmOverrideDefaultDaemonsRequest) {
        uint32_t daemonMask = 0;
        if (memory.Read32(commandBuffer + 4U, &daemonMask) &&
            memory.Write32(commandBuffer,
                           kNdmOverrideDefaultDaemonsResponse) &&
            memory.Write32(commandBuffer + 4U, kResultSuccess)) {
            mNdmDefaultDaemons = daemonMask & 0xFU;
            state.r[0] = kResultSuccess;
            event.Name += ":OverrideDefaultDaemons";
            event.Detail = mNdmDefaultDaemons;
            event.Handled = true;
            mSvcEvents.push_back(std::move(event));
            return {NativeA32HostAction::Resume};
        }
    }
    if (event.Detail == kNdmResetDefaultDaemonsRequest &&
        memory.Write32(commandBuffer,
                       kNdmResetDefaultDaemonsResponse) &&
        memory.Write32(commandBuffer + 4U, kResultSuccess)) {
        mNdmDefaultDaemons = kNdmDefaultDaemons;
        state.r[0] = kResultSuccess;
        event.Name += ":ResetDefaultDaemons";
        event.Detail = mNdmDefaultDaemons;
        event.Handled = true;
        mSvcEvents.push_back(std::move(event));
        return {NativeA32HostAction::Resume};
    }
    if (event.Detail == kNdmGetDefaultDaemonsRequest &&
        memory.Write32(commandBuffer,
                       kNdmGetDefaultDaemonsResponse) &&
        memory.Write32(commandBuffer + 4U, kResultSuccess) &&
        memory.Write32(commandBuffer + 8U, mNdmDefaultDaemons)) {
        state.r[0] = kResultSuccess;
        event.Name += ":GetDefaultDaemons";
        event.Detail = mNdmDefaultDaemons;
        event.Handled = true;
        mSvcEvents.push_back(std::move(event));
        return {NativeA32HostAction::Resume};
    }
    if (event.Detail == kNdmSuspendSchedulerRequest) {
        uint32_t performInBackground = 0;
        if (memory.Read32(commandBuffer + 4U, &performInBackground) &&
            performInBackground <= 1U &&
            memory.Write32(commandBuffer,
                           kNdmSuspendSchedulerResponse) &&
            memory.Write32(commandBuffer + 4U, kResultSuccess)) {
            mNdmSchedulerSuspended = true;
            mNdmSchedulerRunsInBackground = performInBackground != 0U;
            state.r[0] = kResultSuccess;
            event.Name += ":SuspendScheduler:background=" +
                          std::to_string(performInBackground);
            event.Detail = performInBackground;
            event.Handled = true;
            mSvcEvents.push_back(std::move(event));
            return {NativeA32HostAction::Resume};
        }
    }
    if (event.Detail == kNdmResumeSchedulerRequest &&
        memory.Write32(commandBuffer, kNdmResumeSchedulerResponse) &&
        memory.Write32(commandBuffer + 4U, kResultSuccess)) {
        mNdmSchedulerSuspended = false;
        mNdmSchedulerRunsInBackground = false;
        state.r[0] = kResultSuccess;
        event.Name += ":ResumeScheduler";
        event.Handled = true;
        mSvcEvents.push_back(std::move(event));
        return {NativeA32HostAction::Resume};
    }
    mSvcEvents.push_back(std::move(event));
    return {NativeA32HostAction::Wait};
}

// SendSyncRequest on a client session of cfg:u.
NativeA32HostResult NativeA32CtrHostServices::HandleCfgRequest(
    oot3d::recomp::a32::GuestState& state, NativeA32Memory& memory,
    NativeA32HostContext& context, const std::optional<std::string>& sessionType,
    uint32_t commandBuffer, NativeA32CtrSvcEvent event) {
    if (event.Detail == kCfgGetConfigRequest) {
        uint32_t size = 0;
        uint32_t blockId = 0;
        uint32_t descriptor = 0;
        uint32_t address = 0;
        if (memory.Read32(commandBuffer + 4U, &size) &&
            memory.Read32(commandBuffer + 8U, &blockId) &&
            memory.Read32(commandBuffer + 12U, &descriptor) &&
            memory.Read32(commandBuffer + 16U, &address) &&
            (descriptor & 0x8U) != 0U &&
            ((descriptor >> 1U) & 2U) != 0U &&
            (descriptor >> 4U) == size) {
            std::vector<uint8_t> value;
            if (blockId == kCfgSoundOutputModeBlockId && size == 1U) {
                value.push_back(mConfig.SoundOutputMode);
            } else if (blockId == kCfgLanguageBlockId && size == 1U) {
                value.push_back(mConfig.SystemLanguage);
            } else if (blockId == kCfgStereoCameraSettingsBlockId &&
                       size == sizeof(mConfig.StereoCameraSettings)) {
                value.resize(size);
                std::memcpy(value.data(),
                            mConfig.StereoCameraSettings.data(),
                            value.size());
            }
            if (value.size() == size &&
                memory.WriteBytes(address, value) &&
                memory.Write32(commandBuffer, kCfgGetConfigResponse) &&
                memory.Write32(commandBuffer + 4U, kResultSuccess) &&
                memory.Write32(commandBuffer + 8U, descriptor) &&
                memory.Write32(commandBuffer + 12U, address)) {
                state.r[0] = kResultSuccess;
                std::ostringstream configDetail;
                configDetail << ":GetConfig:block=0x" << std::hex
                             << blockId << ":size=0x" << size;
                event.Name += configDetail.str();
                event.Detail = blockId;
                event.Handled = true;
                mSvcEvents.push_back(std::move(event));
                return {NativeA32HostAction::Resume};
            }
        }
    }
    if (event.Detail == kCfgGetRegionRequest &&
        memory.Write32(commandBuffer, kCfgGetRegionResponse) &&
        memory.Write32(commandBuffer + 4U, kResultSuccess) &&
        memory.Write32(commandBuffer + 8U, mConfig.SystemRegion)) {
        state.r[0] = kResultSuccess;
        event.Name +=
            ":GetRegion:" + std::to_string(mConfig.SystemRegion);
        event.Detail = mConfig.SystemRegion;
        event.Handled = true;
        mSvcEvents.push_back(std::move(event));
        return {NativeA32HostAction::Resume};
    }
    mSvcEvents.push_back(std::move(event));
    return {NativeA32HostAction::Wait};
}

// SendSyncRequest on a client session of y2r:u.
NativeA32HostResult NativeA32CtrHostServices::HandleY2rRequest(
    oot3d::recomp::a32::GuestState& state, NativeA32Memory& memory,
    NativeA32HostContext& context, const std::optional<std::string>& sessionType,
    uint32_t commandBuffer, NativeA32CtrSvcEvent event) {
    const uint16_t command = static_cast<uint16_t>(event.Detail >> 16);
    std::vector<uint32_t> arguments((event.Detail >> 6) & 63U);
    bool valid = true;
    for (size_t i = 0; i < arguments.size(); ++i)
        valid &= memory.Read32(commandBuffer + 4U + static_cast<uint32_t>(i) * 4U,
                               &arguments[i]);
    if (valid) {
        auto reply = CtrServices::DispatchY2r(mY2r, command, arguments, memory);
        if (reply.Handled) {
            if (!mY2rCompletionEvent) {
                mY2rCompletionEvent = std::make_shared<KernelObject>();
                mY2rCompletionEvent->Type = "event:y2r_completion";
                mY2rCompletionEvent->ResetType = 0U;
            }
            if (reply.Clear) mY2rCompletionEvent->AvailableCount = 0;
            if (reply.Signal) mY2rCompletionEvent->AvailableCount = 1;
            const uint32_t normalWords = static_cast<uint32_t>(reply.Words.size());
            if (reply.EventHandle) {
                reply.Words.push_back(0U); // Copy one kernel handle.
                reply.Words.push_back(CreateHandle(mY2rCompletionEvent));
            }
            valid = memory.Write32(commandBuffer, uint32_t(command) << 16 |
                normalWords << 6 | (reply.EventHandle ? 2U : 0U));
            for (size_t i = 0; i < reply.Words.size(); ++i)
                valid &= memory.Write32(commandBuffer + 4U + static_cast<uint32_t>(i) * 4U,
                                        reply.Words[i]);
            if (valid) {
                state.r[0] = kResultSuccess;
                event.Handled = true;
                mSvcEvents.push_back(std::move(event));
                if (reply.Signal) WakeSynchronizationWaiters();
                return {NativeA32HostAction::Resume};
            }
        }
    }
    mSvcEvents.push_back(std::move(event));
    return {NativeA32HostAction::Wait};
}

uint16_t NativeA32CtrHostServices::PendingKeyboardLimit() const {
    uint16_t limit = 0;
    if (mKeyboardRequest.size() == 0x400U)
        std::memcpy(&limit, mKeyboardRequest.data() + 0x20, sizeof(limit));
    return limit;
}

// Deliver the keyboard exit only after the user confirms or cancels. This
// runs with the guest stopped, just like the other APT parameter writes.
bool NativeA32CtrHostServices::FinishKeyboard(NativeA32Memory& memory,
                                              const std::u16string& text) {
    const auto limit = PendingKeyboardLimit();
    if (!mAptParameterEvent || !limit || limit > 256 || text.size() > limit ||
        !mKeyboardReply.empty()) return false;
    uint32_t buttons = 0;
    std::memcpy(&buttons, mKeyboardRequest.data() + 4, sizeof(buttons));
    const uint32_t result = buttons == 0U ? 0U : buttons == 1U ?
        (text.empty() ? 1U : 2U) : (text.empty() ? 3U : 5U);
    const uint32_t offset = 0;
    const auto length = static_cast<uint16_t>(text.size());
    if (buttons > 2U || !memory.WriteBytes(mKeyboardOutputAddress,
            {reinterpret_cast<const uint8_t*>(text.c_str()), (text.size() + 1U) * 2U}))
        return false;
    std::memcpy(mKeyboardRequest.data() + 0x138, &result, sizeof(result));
    std::memcpy(mKeyboardRequest.data() + 0x144, &offset, sizeof(offset));
    std::memcpy(mKeyboardRequest.data() + 0x148, &length, sizeof(length));
    mKeyboardReply.swap(mKeyboardRequest);
    mKeyboardOutputAddress = 0;
    mAptParameterEvent->AvailableCount = 1;
    WakeSynchronizationWaiters();
    return true;
}

// SendSyncRequest on a client session of APT:A or APT:U.
NativeA32HostResult NativeA32CtrHostServices::HandleAptRequest(
    oot3d::recomp::a32::GuestState& state, NativeA32Memory& memory,
    NativeA32HostContext& context, const std::optional<std::string>& sessionType,
    uint32_t commandBuffer, NativeA32CtrSvcEvent event) {
    constexpr uint32_t keyboard = 0x401U;
    const auto read = [&](uint32_t index, uint32_t& value) {
        return memory.Read32(commandBuffer + 4U * index, &value);
    };
    const auto acknowledge = [&](const char* name, bool registered = false) -> NativeA32HostResult {
        const uint32_t header = (event.Detail & 0xFFFF0000U) | (registered ? 0x80U : 0x40U);
        if (!memory.Write32(commandBuffer, header) ||
            !memory.Write32(commandBuffer + 4U, kResultSuccess) ||
            (registered && !memory.Write32(commandBuffer + 8U, 1U))) {
            mSvcEvents.push_back(std::move(event));
            return {NativeA32HostAction::Wait};
        }
        state.r[0] = kResultSuccess;
        event.Name += name;
        event.Handled = true;
        mSvcEvents.push_back(std::move(event));
        return {NativeA32HostAction::Resume};
    };
    const auto notify = [&] {
        mAptParameterEvent->AvailableCount = 1;
        WakeSynchronizationWaiters();
    };
    uint32_t id = 0, size = 0, descriptor = 0, address = 0, object = 0, handle = 0;
    uint32_t destination = 0, signal = 0;
    if (event.Detail == 0x003E0080U && read(1, id) && id == mAptApplicationId &&
        read(2, signal) && (signal & 0xFFU) <= 2U)
        return acknowledge(":ReplySleepQuery");
    if (event.Detail == 0x00180040U && read(1, id) && id == keyboard)
        return acknowledge(":PrepareToStartLibraryApplet:keyboard");
    if (event.Detail == 0x00090040U && read(1, id) && id == keyboard)
        return acknowledge(":IsRegistered:keyboard", true);
    if (event.Detail == 0x000C0104U && mAptParameterEvent &&
        read(1, id) && id == mAptApplicationId && read(2, destination) && destination == keyboard &&
        read(3, signal) && signal == 2U && read(4, size) && size == 0x20U &&
        read(7, descriptor) && descriptor == ((size << 14U) | 2U) &&
        read(8, address) && memory.IsMapped(address, size)) {
        uint32_t captureSize = 0;
        if (memory.Read32(address, &captureSize) && captureSize != 0U &&
            captureSize <= 0x100000U && (captureSize & 0xFFFU) == 0U) {
            mKeyboardCaptureSize = captureSize;
            notify();
            return acknowledge(":SendParameter:keyboard-capture");
        }
    }
    if (event.Detail == 0x00400042U && read(1, size) && size == 0x20U &&
        read(2, descriptor) && descriptor == ((size << 14U) | 2U) &&
        read(3, address) && memory.IsMapped(address, size))
        return acknowledge(":SendCaptureBufferInfo");
    if (event.Detail == 0x001E0084U && mAptParameterEvent &&
        read(1, id) && id == keyboard && read(2, size) && size == 0x400U &&
        read(3, object) && object == kCopyHandleDescriptor && read(4, handle) &&
        read(5, descriptor) && descriptor == ((size << 14U) | 2U) && read(6, address)) {
        const auto* block = LookupHandle(handle);
        uint16_t maxLength = 0;
        uint32_t buttons = 0;
        std::vector<uint8_t> config(size);
        // CTR SwkbdState. The reply carries the configuration, while the
        // UTF-16 name and its terminator go in the application's shared page.
        if (block && block->Object->Type == "shared_memory:application" &&
            block->Object->MappedAddress && memory.ReadBytes(address, config) &&
            memory.Read16(address + 0x20U, &maxLength) && maxLength && maxLength <= 256U &&
            memory.Read32(address + 4U, &buttons) && buttons <= 2U &&
            (maxLength + 1U) * 2U <= block->Object->FileSize) {
            if (mKeyboardRequest.empty() && mKeyboardReply.empty()) {
                mKeyboardRequest = std::move(config);
                mKeyboardOutputAddress = *block->Object->MappedAddress;
                if (mConfig.DeferKeyboard)
                    return acknowledge(":StartLibraryApplet:keyboard-pending");
                const auto text = mConfig.ReadKeyboardText ?
                    mConfig.ReadKeyboardText(maxLength) : std::u16string{};
                if (FinishKeyboard(memory, text))
                    return acknowledge(":StartLibraryApplet:keyboard");
            }
        }
    }
    if (event.Detail == kAptSetScreenCapturePostPermissionRequest) {
        uint32_t permission = 0;
        if (memory.Read32(commandBuffer + 4U, &permission) &&
            memory.Write32(commandBuffer,
                           kAptSetScreenCapturePostPermissionResponse) &&
            memory.Write32(commandBuffer + 4U, kResultSuccess)) {
            mAptScreenCapturePostPermission = permission & 0xFU;
            state.r[0] = kResultSuccess;
            event.Name += ":SetScreenCapturePostPermission";
            event.Detail = mAptScreenCapturePostPermission;
            event.Handled = true;
            mSvcEvents.push_back(std::move(event));
            return {NativeA32HostAction::Resume};
        }
    }
    if (event.Detail == kAptGetScreenCapturePostPermissionRequest &&
        memory.Write32(commandBuffer,
                       kAptGetScreenCapturePostPermissionResponse) &&
        memory.Write32(commandBuffer + 4U, kResultSuccess) &&
        memory.Write32(commandBuffer + 8U,
                       mAptScreenCapturePostPermission)) {
        state.r[0] = kResultSuccess;
        event.Name += ":GetScreenCapturePostPermission";
        event.Detail = mAptScreenCapturePostPermission;
        event.Handled = true;
        mSvcEvents.push_back(std::move(event));
        return {NativeA32HostAction::Resume};
    }
    if (event.Detail == kAptGetLockHandleRequest) {
        uint32_t attributes = 0;
        if (memory.Read32(commandBuffer + 4U, &attributes)) {
            if (!mAptLock) {
                mAptLock = std::make_shared<KernelObject>();
                mAptLock->Type = "mutex:apt_lock";
                mAptLock->AvailableCount = 1;
            }
            const uint32_t lock = CreateHandle(mAptLock);
            if (memory.Write32(commandBuffer,
                               kAptGetLockHandleResponse) &&
                memory.Write32(commandBuffer + 4U, kResultSuccess) &&
                memory.Write32(commandBuffer + 8U, attributes) &&
                memory.Write32(commandBuffer + 12U, 0U) &&
                memory.Write32(commandBuffer + 16U,
                               kCopyHandleDescriptor) &&
                memory.Write32(commandBuffer + 20U, lock)) {
                state.r[0] = kResultSuccess;
                event.Name += ":GetLockHandle";
                event.Handled = true;
                mSvcEvents.push_back(std::move(event));
                return {NativeA32HostAction::Resume};
            }
            CloseHandle(lock);
        }
    }
    if (event.Detail == kAptInitializeRequest) {
        uint32_t appletId = 0;
        uint32_t attributes = 0;
        if (memory.Read32(commandBuffer + 4U, &appletId) &&
            memory.Read32(commandBuffer + 8U, &attributes)) {
            if (!mAptNotificationEvent) {
                mAptNotificationEvent =
                    std::make_shared<KernelObject>();
                mAptNotificationEvent->Type = "event:apt_notification";
            }
            if (!mAptParameterEvent) {
                mAptParameterEvent = std::make_shared<KernelObject>();
                mAptParameterEvent->Type = "event:apt_parameter";
                // The first initialized application receives Wakeup.
                mAptParameterEvent->AvailableCount = 1;
            }
            const uint32_t notification =
                CreateHandle(mAptNotificationEvent);
            const uint32_t parameter = CreateHandle(mAptParameterEvent);
            if (memory.Write32(commandBuffer, kAptInitializeResponse) &&
                memory.Write32(commandBuffer + 4U, kResultSuccess) &&
                memory.Write32(commandBuffer + 8U,
                               kTwoCopyHandlesDescriptor) &&
                memory.Write32(commandBuffer + 12U, notification) &&
                memory.Write32(commandBuffer + 16U, parameter)) {
                state.r[0] = kResultSuccess;
                event.Name += ":Initialize";
                event.Handled = true;
                event.Detail = appletId;
                mAptApplicationId = appletId;
                mAptWakeupPending = true;
                mSvcEvents.push_back(std::move(event));
                return {NativeA32HostAction::Resume};
            }
            CloseHandle(notification);
            CloseHandle(parameter);
        }
    }
    if (event.Detail == kAptEnableRequest &&
        memory.Write32(commandBuffer, kAptEnableResponse) &&
        memory.Write32(commandBuffer + 4U, kResultSuccess)) {
        state.r[0] = kResultSuccess;
        event.Name += ":Enable";
        event.Handled = true;
        mSvcEvents.push_back(std::move(event));
        return {NativeA32HostAction::Resume};
    }
    if (event.Detail == kAptNotifyToWaitRequest &&
        memory.Write32(commandBuffer, kAptNotifyToWaitResponse) &&
        memory.Write32(commandBuffer + 4U, kResultSuccess)) {
        state.r[0] = kResultSuccess;
        event.Name += ":NotifyToWait";
        event.Handled = true;
        mSvcEvents.push_back(std::move(event));
        return {NativeA32HostAction::Resume};
    }
    const bool glanceParameter =
        event.Detail == kAptGlanceParameterRequest;
    const bool capture = mKeyboardCaptureSize != 0;
    const bool keyboardExit = !mKeyboardReply.empty();
    if ((glanceParameter || event.Detail == kAptReceiveParameterRequest) &&
        (mAptWakeupPending || capture || keyboardExit)) {
        uint32_t appletId = 0;
        uint32_t bufferSize = 0;
        uint32_t staticDescriptor = 0;
        uint32_t staticAddress = 0;
        const uint32_t staticBufferTable =
            state.thread_pointer + 0x180U;
        if (memory.Read32(commandBuffer + 4U, &appletId) &&
            memory.Read32(commandBuffer + 8U, &bufferSize) &&
            appletId == mAptApplicationId && bufferSize <= 0x1000U &&
            memory.Read32(staticBufferTable, &staticDescriptor) &&
            memory.Read32(staticBufferTable + 4U, &staticAddress) &&
            (staticDescriptor & 0xFU) == 2U &&
            (staticDescriptor >> 14U) >= bufferSize &&
            memory.IsWritable(commandBuffer, 36U) &&
            memory.Fill(staticAddress, bufferSize, 0) &&
            (!keyboardExit || (bufferSize >= mKeyboardReply.size() &&
                               memory.WriteBytes(staticAddress, mKeyboardReply))) &&
            memory.Write32(
                commandBuffer,
                glanceParameter ? kAptGlanceParameterResponse
                                : kAptReceiveParameterResponse) &&
            memory.Write32(commandBuffer + 4U, kResultSuccess) &&
            memory.Write32(commandBuffer + 8U, capture || keyboardExit ? keyboard : 0U) &&
            memory.Write32(commandBuffer + 12U, capture ? 3U : keyboardExit ? 10U : 1U) &&
            memory.Write32(commandBuffer + 16U, static_cast<uint32_t>(mKeyboardReply.size())) &&
            memory.Write32(commandBuffer + 20U,
                           kMoveHandleDescriptor) &&
            memory.Write32(commandBuffer + 24U, 0U) &&
            memory.Write32(commandBuffer + 28U,
                           (bufferSize << 14U) | 2U) &&
            memory.Write32(commandBuffer + 32U, staticAddress)) {
            if (capture) {
                auto block = std::make_shared<KernelObject>();
                block->Type = "shared_memory:apt_capture";
                block->FileSize = mKeyboardCaptureSize;
                memory.Write32(commandBuffer + 24U, CreateHandle(block));
            }
            if (!glanceParameter) {
                mAptWakeupPending = false;
                mKeyboardCaptureSize = 0;
                mKeyboardReply.clear();
            }
            state.r[0] = kResultSuccess;
            event.Name += glanceParameter ? ":GlanceParameter" : ":ReceiveParameter";
            event.Name += capture ? ":Capture" : keyboardExit ? ":KeyboardExit" : ":Wakeup";
            event.Handled = true;
            mSvcEvents.push_back(std::move(event));
            return {NativeA32HostAction::Resume};
        }
    }
    if (event.Detail == kAptAppletUtilityRequest) {
        uint32_t utilityCommand = 0;
        uint32_t inputSize = 0;
        uint32_t outputSize = 0;
        uint32_t inputDescriptor = 0;
        uint32_t inputAddress = 0;
        uint32_t outputDescriptor = 0;
        uint32_t outputAddress = 0;
        uint32_t transition = 0;
        uint8_t shellState = 0;
        const uint32_t staticBufferTable =
            state.thread_pointer + 0x180U;
        if (memory.Read32(commandBuffer + 4U, &utilityCommand) &&
            memory.Read32(commandBuffer + 8U, &inputSize) &&
            memory.Read32(commandBuffer + 12U, &outputSize) &&
            memory.Read32(commandBuffer + 16U, &inputDescriptor) &&
            memory.Read32(commandBuffer + 20U, &inputAddress) &&
            memory.Read32(staticBufferTable, &outputDescriptor) &&
            memory.Read32(staticBufferTable + 4U, &outputAddress)) {
            event.Name += ":AppletUtility:command=" +
                          std::to_string(utilityCommand) +
                          ":input=" + std::to_string(inputSize) +
                          ":output=" + std::to_string(outputSize);
            const bool validStaticBuffers =
                (inputDescriptor & 0xFU) == 2U &&
                ((inputDescriptor >> 10U) & 0xFU) == 1U &&
                (inputDescriptor >> 14U) >= inputSize &&
                (outputDescriptor & 0xFU) == 2U &&
                ((outputDescriptor >> 10U) & 0xFU) == 0U &&
                (outputDescriptor >> 14U) >= outputSize;
            const bool unlockTransition =
                utilityCommand == kAptUtilityUnlockTransition &&
                inputSize == sizeof(uint32_t) && outputSize == 1U &&
                memory.Read32(inputAddress, &transition);
            const bool sleepIfShellClosed =
                utilityCommand == kAptUtilitySleepIfShellClosed &&
                inputSize == sizeof(uint8_t) && outputSize == 1U &&
                memory.Read8(inputAddress, &shellState);
            if (validStaticBuffers &&
                (unlockTransition || sleepIfShellClosed) &&
                memory.Fill(outputAddress, outputSize, 0U) &&
                memory.Write32(commandBuffer,
                               kAptAppletUtilityResponse) &&
                memory.Write32(commandBuffer + 4U, kResultSuccess) &&
                memory.Write32(commandBuffer + 8U, kResultSuccess) &&
                memory.Write32(commandBuffer + 12U,
                               (outputSize << 14U) | 2U) &&
                memory.Write32(commandBuffer + 16U, outputAddress)) {
                state.r[0] = kResultSuccess;
                if (unlockTransition) {
                    event.Name += ":UnlockTransition:" +
                                  std::to_string(transition);
                    event.Detail = transition;
                } else {
                    event.Name += ":SleepIfShellClosed:open";
                    event.Detail = shellState;
                }
                event.Handled = true;
                mSvcEvents.push_back(std::move(event));
                return {NativeA32HostAction::Resume};
            }
        }
    }
    mSvcEvents.push_back(std::move(event));
    return {NativeA32HostAction::Wait};
}

} // namespace Oot3dNativeGame
