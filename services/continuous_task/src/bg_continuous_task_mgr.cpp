/*
 * Copyright (c) 2022-2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "bg_continuous_task_mgr.h"
#include "background_task_mgr_service.h"

#include <sstream>
#include <unistd.h>
#include <fcntl.h>

#include "app_mgr_client.h"
#include "app_mgr_helper.h"
#include "app_mgr_constants.h"
#include "bundle_constants.h"
#include "bundle_manager_helper.h"
#include "common_event_support.h"
#include "common_event_manager.h"
#include "common_utils.h"
#include "errors.h"
#include "hitrace_meter.h"
#include "if_system_ability_manager.h"
#include "hisysevent.h"
#include "iremote_object.h"
#include "iservice_registry.h"
#ifdef HAS_OS_ACCOUNT_PART
#include "os_account_manager.h"
#endif // HAS_OS_ACCOUNT_PART
#include "notification_tools.h"
#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
#include "notification_content.h"
#endif
#include "running_process_info.h"
#include "string_wrapper.h"
#include "system_ability_definition.h"

#include "bgtask_common.h"
#include "bgtask_config.h"
#include "bgtask_hitrace_chain.h"
#include "bgtaskmgr_inner_errors.h"
#include "continuous_task_record.h"
#include "continuous_task_log.h"
#include "system_event_observer.h"
#include "data_storage_helper.h"
#ifdef SUPPORT_GRAPHICS
#include "locale_config.h"
#endif // SUPPORT_GRAPHICS
#include "background_mode.h"
#include "background_sub_mode.h"
#include "continuous_task_cancel_reason.h"
#include "continuous_task_suspend_reason.h"
#include "bg_continuous_task_dumper.h"
#include "user_auth_result.h"
#include "background_task_observer.h"
#include "bgtask_data_mgr.h"
#ifdef GAME_PRE_LAUNCH_ENABLE
#include "game_pre_launch_mgr.h"
#endif
#include "ability_manager_client.h"
#include "ability_running_info.h"
#include "res_type.h"

#ifdef BGTASK_MGR_UNIT_TEST
#define WEAK_FUNC __attribute__((weak))
#else
#define WEAK_FUNC
#endif

extern "C" void ReportDataInProcess(uint32_t resType, int64_t value, const nlohmann::json& payload);

namespace OHOS {
namespace BackgroundTaskMgr {
namespace {
static const char *g_taskPromptResNames[] = {
    "ohos_bgmode_prompt_data_transfer",
    "ohos_bgmode_prompt_audio_playback",
    "ohos_bgmode_prompt_audio_recording",
    "ohos_bgmode_prompt_location",
    "ohos_bgmode_prompt_bluetooth_interaction",
    "ohos_bgmode_prompt_multidevice_connection",
    "ohos_bgmode_prompt_wifi_interaction",
    "ohos_bgmode_prompt_voip",
    "ohos_bgmode_prompt_task_keeping",
    "ohos_bgmode_prompt_default_value",
    "ohos_bgmode_prompt_default_value",
    "ohos_bgmode_prompt_default_value",
    "ohos_bgmode_prompt_default_value",
    "ohos_bgmode_prompt_nearlink",
    "ohos_bgmode_prompt_default_value",
    "ohos_bgsubmode_prompt_usb"
};

static const char *g_taskPromptResNamesSubMode[] = {
    "ohos_bgsubmode_prompt_car_key",
    "ohos_bgsubmode_prompt_media_process",
    "ohos_bgsubmode_prompt_video_broadcast",
    "ohos_bgsubmode_prompt_work_out"
};

static const std::set<uint32_t> g_liveViewTypes = {
    BackgroundMode::DATA_TRANSFER,
    BackgroundMode::AUDIO_RECORDING,
    BackgroundMode::LOCATION,
    BackgroundMode::VOIP,
};

static const char *g_taskNotificationResNames[] = {
    "notification_text_running_task_two_mode",
    "notification_text_running_task_three_mode",
    "notification_text_running_task_exceed",
};

static const char *g_startingTaskNotificationResNames[] = {
    "notification_text_starting_task",
};

static const char *g_btnBannerNotification[] = {
    "btn_allow_time",
    "btn_allow_allowed",
};

static const char *g_textBannerNotification[] = {
    "text_banner_notification_allow_background_keepalive",
};

static const std::map<int32_t, InnerApiReqBgRunningConfig> g_innerApiReqBgRunningConfig = {
    {7022, InnerApiReqBgRunningConfig(BackgroundMode::VOIP, false)},                         // VOIP_SA
    {5520, InnerApiReqBgRunningConfig(BackgroundMode::SPECIAL_SCENARIO_PROCESSING, false)},  // CFWK_SA
    {7878, InnerApiReqBgRunningConfig(BackgroundMode::AUDIO_PLAYBACK, true)},                // AUDIO_CONNECT_SA
    {7011, InnerApiReqBgRunningConfig(BackgroundMode::NEARBY_DATA_TRANSFER, false)},         // GAME_SERVICE_SA
#ifdef FEATURE_PRODUCT_WATCH
    {7500, InnerApiReqBgRunningConfig(BackgroundMode::WORKOUT, false)},  // HEALTHSPORT_SA
#else
    {7259, InnerApiReqBgRunningConfig(BackgroundMode::WORKOUT, false)},  // HEALTHSPORT_SA
#endif
};

static constexpr char XPOWER_HISYSEVENT_DOMAIN[] = "POWERTHERMAL";
static constexpr char SEPARATOR[] = "_";
static constexpr char DUMP_PARAM_LIST_ALL[] = "--all";
static constexpr char DUMP_PARAM_CANCEL_ALL[] = "--cancel_all";
static constexpr char DUMP_PARAM_CANCEL[] = "--cancel";
static constexpr char DUMP_PARAM_GET[] = "--get";
static constexpr char DUMP_INNER_TASK[] = "--inner_task";
static constexpr char BGMODE_PERMISSION[] = "ohos.permission.KEEP_BACKGROUND_RUNNING";
static constexpr char BGMODE_PERMISSION_SYSTEM[] = "ohos.permission.KEEP_BACKGROUND_RUNNING_SYSTEM";
static constexpr char BGMODE_PERMISSION_SPECIAL_SCENARIO[] = "ohos.permission.KEEP_BACKGROUND_RUNNING_SPECIAL_SCENARIO";
static constexpr char BG_TASK_RES_BUNDLE_NAME[] = "com.ohos.backgroundtaskmgr.resources";
static constexpr char BG_TASK_SUB_MODE_TYPE[] = "subMode";
static constexpr char NAVIGATION[] = "NAVIGATION";
static constexpr char PROGRESS[] = "PROGRESS";
static constexpr uint32_t SYSTEM_APP_BGMODE_WIFI_INTERACTION = 64;
static constexpr uint32_t PC_BGMODE_TASK_KEEPING = 256;
static constexpr uint32_t BGMODE_SPECIAL_SCENARIO_PROCESSING = 4096;
static constexpr uint32_t BGMODE_USB_CONNECTION = 16384;
static constexpr int32_t DELAY_TIME = 2000;
static constexpr int32_t RECLAIM_MEMORY_DELAY_TIME = 20 * 60 * 1000;
static constexpr int32_t MAX_DUMP_PARAM_NUMS = 3;
static constexpr int32_t ILLEGAL_NOTIFICATION_ID = -2;
static constexpr int32_t MAX_NOTIFICATION_TEXT_TYPE = 3;
static constexpr uint32_t INVALID_BGMODE = 0;
static constexpr uint32_t BG_MODE_INDEX_HEAD = 1;
static constexpr uint32_t BGMODE_NUMS = 10;
static constexpr uint32_t AVSESSION_SA_UID = 6700;
static constexpr uint32_t CONTINUOUS_TASK_SUSPEND = 2;
static constexpr uint32_t CONTINUOUS_TASK_ACTIVE = 1 << 2;
static constexpr uint32_t NOTIFY_AUDIO_PLAYBACK_DELAY_TIME = 65 * 1000;
static constexpr uint32_t NOTIFY_AVSESSION_DELAY_TIME = 5 * 1000;
static constexpr uint32_t LIVE_VIEW_CANCEL_NOTIFY_DELAY_TIME = 3000;
static constexpr uint32_t ALL_MODES = 0xFF;
static constexpr uint32_t ABILITY_TASK_MAX_NUM = 10;
static constexpr uint32_t USB_CONNECTION_BITWISH = 2;
#ifndef HAS_OS_ACCOUNT_PART
constexpr int32_t DEFAULT_OS_ACCOUNT_ID = 0; // 0 is the default id when there is no os_account part
constexpr int32_t UID_TRANSFORM_DIVISOR = 200000;
static void GetOsAccountIdFromUid(int32_t uid, int32_t &osAccountId)
{
    osAccountId = uid / UID_TRANSFORM_DIVISOR;
}
#endif // HAS_OS_ACCOUNT_PART
}

#define GET_DISABLE_REQUEST_RESULT_RETURN(uid)                                                  \
    do {                                                                                        \
        if (disableRequestUidList_.count(uid) > 0) {                                            \
            BGTASK_LOGE("uid: %{public}d is disable request", uid);                             \
            return ERR_BGTASK_MALICIOUS_CONTINUOUSTASK;                                         \
        }                                                                                       \
    } while (0)

BgContinuousTaskMgr::BgContinuousTaskMgr() {}

BgContinuousTaskMgr::~BgContinuousTaskMgr() {}

bool BgContinuousTaskMgr::Init(const std::shared_ptr<AppExecFwk::EventRunner>& runner)
{
    BGTASK_LOGI("BgContinuousTaskMgr service init start");
    if (runner == nullptr) {
        BGTASK_LOGE("BgContinuousTaskMgr runner create failed!");
        return false;
    }
    handler_ = std::make_shared<OHOS::AppExecFwk::EventHandler>(runner);
    if (handler_ == nullptr) {
        BGTASK_LOGE("BgContinuousTaskMgr handler create failed!");
        return false;
    }
    authCallbackDeathRecipient_ = new (std::nothrow)
        AuthExpiredCallbackDeathRecipient(DelayedSingleton<BackgroundTaskMgrService>::GetInstance().get());
    std::string identity = IPCSkeleton::ResetCallingIdentity();
    bgTaskUid_ = IPCSkeleton::GetCallingUid();
    BGTASK_LOGI("BgContinuousTaskMgr service uid is: %{public}d", bgTaskUid_);
    IPCSkeleton::SetCallingIdentity(identity);
    auto registerTask = [this]() { this->InitNecessaryState(); };
    handler_->PostSyncTask(registerTask);
    auto self = shared_from_this();
    auto reclaimTask = [self]() {
        if (self) {
            self->ReclaimProcessMemory(getpid());
        }
    };
    handler_->PostTask(reclaimTask, RECLAIM_MEMORY_DELAY_TIME);
    return true;
}

void BgContinuousTaskMgr::ReclaimProcessMemory(int32_t pid)
{
    BGTASK_LOGI("BgContinuousTaskMgr reclaimProcessMemory pid: %{public}d start.", pid);
    if (pid <= 0) {
        return;
    }
    std::string path = "/proc/" + std::to_string(pid) + "/reclaim";
    std::string contentStr = "1";
    FILE *file = fopen(path.c_str(), "w");
    if (file == nullptr) {
        BGTASK_LOGE("Fail to open file: %{private}s, errno: %{public}s", path.c_str(), strerror(errno));
        return;
    }
    size_t res = fwrite(contentStr.c_str(), 1, contentStr.length(), file);
    if (res != contentStr.length()) {
        BGTASK_LOGE("Fail to write file: %{private}s, errno: %{public}s", path.c_str(), strerror(errno));
    }
    int closeResult = fclose(file);
    if (closeResult < 0) {
        BGTASK_LOGE("Fail to close file: %{private}s, errno: %{public}s", path.c_str(), strerror(errno));
    }
    BGTASK_LOGI("BgContinuousTaskMgr reclaimProcessMemory pid: %{public}d end.", pid);
}

std::shared_ptr<AppExecFwk::EventHandler> BgContinuousTaskMgr::GetHandler() const
{
    return handler_;
}

void BgContinuousTaskMgr::Clear()
{
    if (handler_ != nullptr) {
        handler_->PostSyncTask([this]() {
            ClearInner();
        });
    }
}

void BgContinuousTaskMgr::ClearInner()
{
#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
    if (subscriber_ != nullptr) {
        Notification::NotificationHelper::UnSubscribeNotification(*subscriber_);
    }
#endif
    if (systemEventListener_ != nullptr) {
        systemEventListener_->Unsubscribe();
    }
    if (dialogClickListener_ != nullptr) {
        dialogClickListener_->Unsubscribe();
    }
    if (bannerNotificationClickListener_ != nullptr) {
        bannerNotificationClickListener_->Unsubscribe();
    }
}

void BgContinuousTaskMgr::InitNecessaryState()
{
    sptr<ISystemAbilityManager> systemAbilityManager
        = SystemAbilityManagerClient::GetInstance().GetSystemAbilityManager();
    if (systemAbilityManager == nullptr
        || systemAbilityManager->CheckSystemAbility(APP_MGR_SERVICE_ID) == nullptr
        || systemAbilityManager->CheckSystemAbility(BUNDLE_MGR_SERVICE_SYS_ABILITY_ID) == nullptr
#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
        || systemAbilityManager->CheckSystemAbility(ADVANCED_NOTIFICATION_SERVICE_ABILITY_ID) == nullptr
#endif
        || systemAbilityManager->CheckSystemAbility(COMMON_EVENT_SERVICE_ID) == nullptr
        || systemAbilityManager->CheckSystemAbility(RES_SCHED_SYS_ABILITY_ID) == nullptr) {
        BGTASK_LOGW("request system service is not ready yet!");
        auto task = [weak = weak_from_this()]() {
            if (auto self = weak.lock()) {
                self->InitNecessaryState();
            }
        };
        handler_->PostTask(task, DELAY_TIME);
        return;
    }
    if (!RegisterNotificationSubscriber()) {
        return;
    }
    if (!RegisterSysCommEventListener()) {
        return;
    }
    if (!RegisterDialogClickListener()) {
        return;
    }
    if (!RegisterBannerNotificationClickListener()) {
        return;
    }
    InitRequiredResourceInfo();
}

void BgContinuousTaskMgr::HandlePersistenceData()
{
    BGTASK_LOGI("service restart, restore data");
    DelayedSingleton<DataStorageHelper>::GetInstance()->RestoreTaskRecord(continuousTaskInfosMap_);
    std::vector<AppExecFwk::RunningProcessInfo> allAppProcessInfos;
    if (!AppMgrHelper::GetInstance()->GetAllRunningProcesses(allAppProcessInfos)) {
        BGTASK_LOGE("get all running process fail.");
        return;
    }
    CheckPersistenceData(allAppProcessInfos);
    DelayedSingleton<DataStorageHelper>::GetInstance()->RefreshTaskRecord(continuousTaskInfosMap_);
    RestoreApplyRecord();
    DelayedSingleton<DataStorageHelper>::GetInstance()->RestoreAuthRecord(bannerNotificationRecord_);
    DelayedSingleton<DataStorageHelper>::GetInstance()->RefreshAuthRecord(bannerNotificationRecord_);
}

void BgContinuousTaskMgr::RestoreApplyRecord()
{
    appOnForeground_.clear();
    std::vector<AppExecFwk::AppStateData> fgApps;
    if (!AppMgrHelper::GetInstance()->GetForegroundApplications(fgApps)) {
        BGTASK_LOGE("get foreground app fail.");
        return;
    }
    for (const auto &appStateData : fgApps) {
        appOnForeground_.insert(appStateData.uid);
        BGTASK_LOGI("restore apply record, uid: %{public}d on front", appStateData.uid);
    }
    applyTaskOnForeground_.clear();
    for (const auto &task : continuousTaskInfosMap_) {
        if (!task.second) {
            continue;
        }
        int32_t uid = task.second->GetUid();
        std::vector<uint32_t> bgModeIds = task.second->bgModeIds_;
        if (applyTaskOnForeground_.find(uid) == applyTaskOnForeground_.end()) {
            std::string modeStr = CommonUtils::ModesToString(bgModeIds);
            BGTASK_LOGI("uid: %{public}d restore apply record, continuous modes: %{public}s", uid, modeStr.c_str());
            applyTaskOnForeground_.emplace(uid, bgModeIds);
            continue;
        }
        std::vector<uint32_t> appliedModeIds = applyTaskOnForeground_.at(uid);
        applyTaskOnForeground_.erase(uid);
        for (const auto &mode : bgModeIds) {
            if (!std::count(appliedModeIds.begin(), appliedModeIds.end(), mode)) {
                appliedModeIds.push_back(mode);
            }
        }
        std::string modeStr = CommonUtils::ModesToString(appliedModeIds);
        BGTASK_LOGI("uid: %{public}d restore apply record, continuous modes: %{public}s", uid, modeStr.c_str());
        applyTaskOnForeground_.emplace(uid, appliedModeIds);
    }
}

bool BgContinuousTaskMgr::CheckProcessUidInfo(const std::vector<AppExecFwk::RunningProcessInfo> &allProcesses,
    int32_t uid)
{
    for (const auto &runningProcessInfo : allProcesses) {
        if (runningProcessInfo.uid_ == uid) {
            return true;
        }
    }
    return false;
}

void BgContinuousTaskMgr::RecoverRenderPid(std::shared_ptr<ContinuousTaskRecord> record)
{
    if (record->renderPids_.empty()) {
        return;
    }
    if (!CheckRenderPids(record->uid_, record->renderPids_)) {
        record->renderPids_.clear();
    }
}

void BgContinuousTaskMgr::CheckPersistenceData(const std::vector<AppExecFwk::RunningProcessInfo> &allProcesses)
{
    auto iter = continuousTaskInfosMap_.begin();
    int32_t maxNotificationId = -1;
    int32_t maxContinuousTaskId = -1;

    while (iter != continuousTaskInfosMap_.end()) {
        auto record = iter->second;
        bool pidIsAlive = checkPidCondition(allProcesses, record->GetPid());
        int32_t notificationId = record->GetNotificationId();
        if (notificationId > maxNotificationId) {
            maxNotificationId = notificationId;
        }
        if (record->continuousTaskId_ > maxContinuousTaskId) {
            maxContinuousTaskId = record->continuousTaskId_;
        }

        if (pidIsAlive) {
            RecoverRenderPid(record);
            SetCachedBundleInfo(record);
            if (record->GetNotificationId() == -1) {
                BGTASK_LOGI("notification id is -1, continue");
                iter++;
                continue;
            }
            HandleActiveNotification(record);
            BGTASK_LOGI("restore uid: %{public}d, bundleName: %{public}s, notification id: %{public}d",
                record->GetUid(), record->GetBundleName().c_str(), record->GetNotificationId());
            iter++;
        } else {
            BGTASK_LOGI("process %{public}d die, not restore notification id %{public}d", record->GetPid(),
                record->GetNotificationId());
            iter = continuousTaskInfosMap_.erase(iter);
            CancelNotification(record);
        }
    }
    if (maxNotificationId != -1) {
        BGTASK_LOGI("set maxNotificationId %{public}d", maxNotificationId);
        NotificationTools::SetNotificationIdIndex(maxNotificationId);
    }
    if (maxContinuousTaskId != -1) {
        BGTASK_LOGI("set maxContinuousTaskId %{public}d", maxContinuousTaskId);
        continuousTaskIdIndex_ = maxContinuousTaskId;
    }
}

bool BgContinuousTaskMgr::checkPidCondition(const std::vector<AppExecFwk::RunningProcessInfo> &allProcesses,
    int32_t pid)
{
    auto findPid = [pid](const auto &target) {
        return pid == target.pid_;
    };
    auto findPidIter = find_if(allProcesses.begin(), allProcesses.end(), findPid);
    return findPidIter != allProcesses.end();
}

bool BgContinuousTaskMgr::checkNotificationCondition(const std::set<std::string> &notificationLabels,
    const std::string &label)
{
#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
    auto findLabel = [label](const auto &target) {
        return label == target;
    };
    auto findLabelIter = find_if(notificationLabels.begin(), notificationLabels.end(), findLabel);
    return findLabelIter != notificationLabels.end();
#else
    return true;
#endif
}

void BgContinuousTaskMgr::InitRequiredResourceInfo()
{
    InitNotificationText();
    if (!GetNotificationPrompt()) {
        BGTASK_LOGW("init required resource info failed");
    }
    HandlePersistenceData();
    isSysReady_.store(true);
    DelayedSingleton<BackgroundTaskMgrService>::GetInstance()->SetReady(ServiceReadyState::CONTINUOUS_SERVICE_READY);
    BGTASK_LOGI("SetReady CONTINUOUS_SERVICE_READY");
}

void BgContinuousTaskMgr::InitNotificationText()
{
    modeForNotificationText_.emplace(static_cast<uint32_t>(BackgroundMode::DATA_TRANSFER),
        std::make_pair("notification_text_data_transfer", ""));
    modeForNotificationText_.emplace(static_cast<uint32_t>(BackgroundMode::AUDIO_PLAYBACK),
        std::make_pair("notification_text_audio_playbackr", ""));
    modeForNotificationText_.emplace(static_cast<uint32_t>(BackgroundMode::AUDIO_RECORDING),
        std::make_pair("notification_text_audio_recording", ""));
    modeForNotificationText_.emplace(static_cast<uint32_t>(BackgroundMode::LOCATION),
        std::make_pair("notification_text_location", ""));
    modeForNotificationText_.emplace(static_cast<uint32_t>(BackgroundMode::BLUETOOTH_INTERACTION),
        std::make_pair("notification_text_bluetooth_interactionn", ""));
    modeForNotificationText_.emplace(static_cast<uint32_t>(BackgroundMode::MULTI_DEVICE_CONNECTION),
        std::make_pair("notification_text_multidevice_connection", ""));
    modeForNotificationText_.emplace(static_cast<uint32_t>(BackgroundMode::WIFI_INTERACTION),
        std::make_pair("notification_text_wifi_interaction", ""));
    modeForNotificationText_.emplace(static_cast<uint32_t>(BackgroundMode::VOIP),
        std::make_pair("notification_text_voip", ""));
    modeForNotificationText_.emplace(static_cast<uint32_t>(BackgroundMode::TASK_KEEPING),
        std::make_pair("notification_text_task_keeping", ""));
    modeForNotificationText_.emplace(static_cast<uint32_t>(BackgroundMode::NEARLINK),
        std::make_pair("notification_text_nearlink", ""));
    modeForNotificationText_.emplace(static_cast<uint32_t>(BackgroundMode::USB_CONNECTION),
        std::make_pair("notification_text_usb", ""));
}

bool BgContinuousTaskMgr::RegisterNotificationSubscriber()
{
    bool res = true;
#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
    subscriber_ = std::make_shared<TaskNotificationSubscriber>();
    auto subscribeInfo = sptr<NotificationSubscribeInfo>::MakeSptr();
    if (Notification::NotificationHelper::SubscribeNotification(subscriber_, subscribeInfo) != ERR_OK) {
        BGTASK_LOGE("SubscribeNotification failed!");
        res = false;
    }
#endif
    return res;
}

std::shared_ptr<Global::Resource::ResourceManager> BgContinuousTaskMgr::GetBundleResMgr(
    const AppExecFwk::BundleInfo &bundleInfo)
{
    std::shared_ptr<Global::Resource::ResourceManager> resourceManager(Global::Resource::CreateResourceManager());
    if (!resourceManager) {
        BGTASK_LOGE("create resourceManager failed");
        return nullptr;
    }
    for (auto hapModuleInfo : bundleInfo.hapModuleInfos) {
        std::string moduleResPath = hapModuleInfo.hapPath.empty() ? hapModuleInfo.resourcePath : hapModuleInfo.hapPath;
        if (moduleResPath.empty()) {
            continue;
        }
        BGTASK_LOGD("GetBundleResMgr, moduleResPath: %{private}s", moduleResPath.c_str());
        if (!resourceManager->AddResource(moduleResPath.c_str())) {
            BGTASK_LOGW("GetBundleResMgr AddResource failed");
        }
    }
    std::unique_ptr<Global::Resource::ResConfig> resConfig(Global::Resource::CreateResConfig());
    if (resConfig == nullptr) {
        return nullptr;
    }
#ifdef SUPPORT_GRAPHICS
    UErrorCode status = U_ZERO_ERROR;
    icu::Locale locale = icu::Locale::forLanguageTag(Global::I18n::LocaleConfig::GetSystemLanguage(), status);
    resConfig->SetLocaleInfo(locale);
#endif // SUPPORT_GRAPHICS
    resourceManager->UpdateResConfig(*resConfig);
    return resourceManager;
}

bool BgContinuousTaskMgr::GetNotificationPrompt()
{
    BgTaskHiTraceChain traceChain(__func__);
    continuousTaskText_.clear();
    continuousTaskSubText_.clear();
    AppExecFwk::BundleInfo bundleInfo;
    if (!BundleManagerHelper::GetInstance()->GetBundleInfo(BG_TASK_RES_BUNDLE_NAME,
        AppExecFwk::BundleFlag::GET_BUNDLE_WITH_ABILITIES, bundleInfo)) {
        BGTASK_LOGE("get background task res: %{public}s bundle info failed", BG_TASK_RES_BUNDLE_NAME);
        return false;
    }
    auto resourceManager = GetBundleResMgr(bundleInfo);
    if (resourceManager == nullptr) {
        BGTASK_LOGE("Get bgtask resource hap manager failed");
        return false;
    }
    std::string taskText {""};
    for (std::string name : g_taskPromptResNames) {
        resourceManager->GetStringByName(name.c_str(), taskText);
        if (taskText.empty()) {
            BGTASK_LOGE("get continuous task notification text failed!");
            return false;
        }
        BGTASK_LOGI("get taskText: %{public}s", taskText.c_str());
        continuousTaskText_.push_back(taskText);
    }
    std::string taskSubText {""};
    for (std::string name : g_taskPromptResNamesSubMode) {
        resourceManager->GetStringByName(name.c_str(), taskSubText);
        if (taskSubText.empty()) {
            BGTASK_LOGE("get continuous task notification sub text failed!");
            return false;
        }
        BGTASK_LOGI("get sub taskSubText: %{public}s", taskSubText.c_str());
        continuousTaskSubText_.push_back(taskSubText);
    }
    return GetNotificationTextForMode(resourceManager);
}

bool BgContinuousTaskMgr::GetNotificationTextForMode(
    std::shared_ptr<Global::Resource::ResourceManager> &resourceManager)
{
    if (resourceManager == nullptr) {
        BGTASK_LOGE("Get bgtask resource hap manager failed");
        return false;
    }
    std::string modeNotificationText {""};
    for (auto &iter : modeForNotificationText_) {
        std::string modeDbid = iter.second.first.c_str();
        resourceManager->GetStringByName(modeDbid.c_str(), modeNotificationText);
        if (modeNotificationText.empty()) {
            BGTASK_LOGE("get modeNotificationText failed, resId: %{public}s.", modeDbid.c_str());
            return false;
        }
        BGTASK_LOGI("get modeNotificationText success, resId: %{public}s, notification text: %{public}s.",
            modeDbid.c_str(), modeNotificationText.c_str());
        iter.second.second = modeNotificationText;
    }
    startingTaskText_.clear();
    std::string startTaskText {""};
    for (const std::string &name : g_startingTaskNotificationResNames) {
        resourceManager->GetStringByName(name.c_str(), startTaskText);
        if (startTaskText.empty()) {
            BGTASK_LOGE("get startingTaskText failed!");
            return false;
        }
        BGTASK_LOGI("get startTaskText: %{public}s", startTaskText.c_str());
        startingTaskText_.push_back(startTaskText);
    }
    bannerNotificationBtn_.clear();
    std::string btnText {""};
    for (const std::string &name : g_btnBannerNotification) {
        resourceManager->GetStringByName(name.c_str(), btnText);
        if (btnText.empty()) {
            BGTASK_LOGE("get banner notification btn text failed!");
            return false;
        }
        BGTASK_LOGI("get btn text: %{public}s", btnText.c_str());
        bannerNotificationBtn_.push_back(btnText);
    }
    return true;
}

__attribute__((no_sanitize("cfi"))) bool BgContinuousTaskMgr::RegisterSysCommEventListener()
{
    bool res = true;
    EventFwk::MatchingSkills matchingSkills;
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_CHANGED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REPLACED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_BUNDLE_REMOVED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_FULLY_REMOVED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_DATA_CLEARED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_ADDED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_REMOVED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_USER_SWITCHED);
    matchingSkills.AddEvent(EventFwk::CommonEventSupport::COMMON_EVENT_BUNDLE_RESOURCES_CHANGED);
    EventFwk::CommonEventSubscribeInfo commonEventSubscribeInfo(matchingSkills);
    systemEventListener_ = std::make_shared<SystemEventObserver>(commonEventSubscribeInfo);
    if (systemEventListener_ != nullptr) {
        systemEventListener_->SetEventHandler(handler_);
        systemEventListener_->SetBgContinuousTaskMgr(shared_from_this());
        res = systemEventListener_->Subscribe();
    }
    return res;
}

__attribute__((no_sanitize("cfi"))) bool BgContinuousTaskMgr::RegisterBannerNotificationClickListener()
{
    bool res = true;
    EventFwk::MatchingSkills matchingSkills;
    // 注册横幅通知的点击事件
    matchingSkills.AddEvent(BGTASK_BANNER_NOTIFICATION_ACTION_NAME);
    EventFwk::CommonEventSubscribeInfo subscribeInfo(matchingSkills);
    subscribeInfo.SetPermission("ohos.permission.GRANT_SENSITIVE_PERMISSIONS");
    subscribeInfo.SetThreadMode(EventFwk::CommonEventSubscribeInfo::COMMON);
    bannerNotificationClickListener_ = std::make_shared<BannerNotificationEventObserver>(subscribeInfo);
    if (bannerNotificationClickListener_ != nullptr) {
        bannerNotificationClickListener_->SetEventHandler(handler_);
        bannerNotificationClickListener_->SetBgContinuousTaskMgr(shared_from_this());
        res = bannerNotificationClickListener_->Subscribe();
    }
    return res;
}

__attribute__((no_sanitize("cfi"))) bool BgContinuousTaskMgr::RegisterDialogClickListener()
{
    bool res = true;
    EventFwk::MatchingSkills matchingSkills;
    matchingSkills.AddEvent(BGTASK_AUTH_DIALOG_EVENT_NAME);
    EventFwk::CommonEventSubscribeInfo subscribeInfo(matchingSkills);
    subscribeInfo.SetPublisherBundleName(BGTASK_BUNDLE_NAME);
    dialogClickListener_ = std::make_shared<DialogEventObserver>(subscribeInfo);
    if (dialogClickListener_ != nullptr) {
        dialogClickListener_->SetEventHandler(handler_);
        dialogClickListener_->SetBgContinuousTaskMgr(shared_from_this());
        res = dialogClickListener_->Subscribe();
    }
    return res;
}

int32_t BgContinuousTaskMgr::GetBgTaskUid()
{
    return bgTaskUid_;
}

bool BgContinuousTaskMgr::SetCachedBundleInfo(const std::shared_ptr<ContinuousTaskRecord> &record)
{
    int32_t uid = record->uid_;
    if (cachedBundleInfos_.count(uid)) {
        return true;
    }
    BgTaskHiTraceChain traceChain(__func__);
    AppExecFwk::BundleInfo bundleInfo;
    int32_t userId = record->userId_;
    std::string bundleName = record->bundleName_;
    if (!BundleManagerHelper::GetInstance()->GetBundleInfo(bundleName,
        AppExecFwk::BundleFlag::GET_BUNDLE_WITH_ABILITIES, bundleInfo, userId)) {
        BGTASK_LOGE("get bundle info: %{public}s failure!", bundleName.c_str());
        return false;
    }

    CachedBundleInfo cachedBundleInfo = CachedBundleInfo();
    cachedBundleInfo.appName_ = GetMainAbilityLabel(bundleName, userId);
    if (AddAbilityBgModeInfos(bundleInfo, cachedBundleInfo, record)) {
        cachedBundleInfos_.emplace(uid, cachedBundleInfo);
        return true;
    }
    return false;
}

bool BgContinuousTaskMgr::AddAbilityBgModeInfos(const AppExecFwk::BundleInfo &bundleInfo,
    CachedBundleInfo &cachedBundleInfo, const std::shared_ptr<ContinuousTaskRecord> &record)
{
    for (auto abilityInfo : bundleInfo.abilityInfos) {
        if (abilityInfo.backgroundModes != INVALID_BGMODE) {
            cachedBundleInfo.abilityBgMode_.emplace(abilityInfo.name, abilityInfo.backgroundModes);
            BGTASK_LOGI("abilityName: %{public}s, abilityNameHash: %{public}s, Background Mode: %{public}u.",
                abilityInfo.name.c_str(), std::to_string(std::hash<std::string>()(abilityInfo.name)).c_str(),
                abilityInfo.backgroundModes);
        }
    }
    if (cachedBundleInfo.abilityBgMode_.empty()) {
        if (record->needNotificationForInnerApi_ && record->isFromComponent_) {
            cachedBundleInfo.abilityBgMode_.emplace(record->abilityName_, BackgroundMode::AUDIO_PLAYBACK);
            return true;
        }
        return false;
    }
    return true;
}

ErrCode BgContinuousTaskMgr::CheckBgmodeType(uint32_t configuredBgMode, uint32_t requestedBgModeId,
    bool isNewApi, const std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord)
{
    BgTaskHiTraceChain traceChain(__func__);
    if (!isNewApi) {
        if (configuredBgMode == INVALID_BGMODE) {
            BGTASK_LOGE("ability without background mode config");
            return ERR_BGMODE_NULL_OR_TYPE_ERR;
        }
        if (requestedBgModeId != INVALID_BGMODE) {
            BGTASK_LOGE("invalid requestedBgModeId:%{public}u", requestedBgModeId);
            return ERR_BGMODE_NULL_OR_TYPE_ERR;
        }
        return ERR_OK;
    }
    return CheckBgmodeTypeNewApi(configuredBgMode, requestedBgModeId, continuousTaskRecord);
}

ErrCode BgContinuousTaskMgr::CheckBgmodeTypeNewApi(uint32_t configuredBgMode, uint32_t requestedBgModeId,
    const std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord)
{
    if (requestedBgModeId == INVALID_BGMODE) {
        BGTASK_LOGE("invalid requestedBgModeId:%{public}u", requestedBgModeId);
        return ERR_BGTASK_INVALID_BGMODE;
    }
    uint32_t recordedBgMode = BG_MODE_INDEX_HEAD << (requestedBgModeId - 1);
    if (requestedBgModeId == BackgroundMode::USB_CONNECTION) {
        recordedBgMode = BG_MODE_INDEX_HEAD << (requestedBgModeId - USB_CONNECTION_BITWISH);
    }
    if (recordedBgMode == SYSTEM_APP_BGMODE_WIFI_INTERACTION && !continuousTaskRecord->IsSystem()) {
        BGTASK_LOGE("wifiInteraction background mode only support for system app");
        return ERR_BGTASK_NOT_SYSTEM_APP;
    }
    if (recordedBgMode == PC_BGMODE_TASK_KEEPING && !AllowUseTaskKeeping(continuousTaskRecord)) {
        BGTASK_LOGE("task keeping is not supported, please set param persist.sys.bgtask_support_task_keeping.");
        return ERR_BGTASK_KEEPING_TASK_VERIFY_ERR;
    }
    if (recordedBgMode == BGMODE_SPECIAL_SCENARIO_PROCESSING) {
        ErrCode ret = AllowUseSpecial(continuousTaskRecord);
        if (ret != ERR_OK) {
            return ret;
        }
    }
    if ((recordedBgMode == BGMODE_AUDIO_PLAYBACK || recordedBgMode == BGMODE_AUDIO_RECORDING ||
        recordedBgMode == BGMODE_VOIP) && continuousTaskRecord->isByRequestObject_) {
        uint32_t avPlayBackAndRecordMode =
            BG_MODE_INDEX_HEAD << (BackgroundTaskMode::MODE_AV_PLAYBACK_AND_RECORD - 1);
        if ((configuredBgMode & avPlayBackAndRecordMode) != 0) {
            return ERR_OK;
        }
    }
    if (recordedBgMode == BGMODE_USB_CONNECTION) {
#ifndef SUPPORT_USB_CONNECTION
        return ERR_BGTASK_CONTINUOUS_MODE_USB_NOT_SUPPORT_DEVICETYPE;
#endif
    }
    if ((configuredBgMode & recordedBgMode) == 0) {
        BGTASK_LOGE("requested background mode is not declared in config file, configured: %{public}d,"
            "%{public}u", configuredBgMode, requestedBgModeId);
        return ERR_BGTASK_INVALID_BGMODE;
    }
    return ERR_OK;
}

bool BgContinuousTaskMgr::AllowUseTaskKeeping(const std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord)
{
    if (SUPPORT_TASK_KEEPING) {
        return true;
    }
    std::string bundleName = continuousTaskRecord->GetBundleName();
    if (DelayedSingleton<BgtaskConfig>::GetInstance()->IsTaskKeepingExemptedQuatoApp(bundleName)) {
        return true;
    }
    if (CheckSpecialScenarioACLPermission(continuousTaskRecord->callingTokenId_) && !continuousTaskRecord->isSystem_) {
        return true;
    }
    return false;
}

bool BgContinuousTaskMgr::CheckSpecialScenarioACLPermission(uint64_t callingTokenId)
{
    return BundleManagerHelper::GetInstance()->CheckACLPermission(BGMODE_PERMISSION_SYSTEM, callingTokenId) ||
        BundleManagerHelper::GetInstance()->CheckACLPermission(BGMODE_PERMISSION_SPECIAL_SCENARIO, callingTokenId);
}

ErrCode BgContinuousTaskMgr::AllowUseSpecial(const std::shared_ptr<ContinuousTaskRecord> record)
{
    if (!DelayedSingleton<BgtaskConfig>::GetInstance()->IsSpecialExemptedQuatoApp(record->bundleName_)) {
        if (!CheckSpecialScenarioACLPermission(record->callingTokenId_)) {
            BGTASK_LOGE("bundleName: %{public}s have no acl permission", record->bundleName_.c_str());
            return ERR_BGTASK_CONTINUOUS_APP_NOT_HAVE_BGMODE_PERMISSION_SYSTEM;
        }
        if (record->isSystem_) {
            BGTASK_LOGE("bundleName: %{public}s is system app, cannot use acl permission", record->bundleName_.c_str());
            return ERR_BGTASK_CONTINUOUS_SYSTEM_APP_NOT_SUPPORT_ACL;
        }
    }
#ifndef SUPPORT_AUTH
    return ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_NOTSUPPORT_DEVICE;
#endif
    return ERR_OK;
}

uint32_t BgContinuousTaskMgr::GetBackgroundModeInfo(int32_t uid, const std::string &abilityName)
{
    if (cachedBundleInfos_.find(uid) != cachedBundleInfos_.end()) {
        auto cachedBundleInfo = cachedBundleInfos_.at(uid);
        if (cachedBundleInfo.abilityBgMode_.find(abilityName) !=
            cachedBundleInfo.abilityBgMode_.end()) {
            return cachedBundleInfo.abilityBgMode_.at(abilityName);
        }
    }
    BGTASK_LOGI("get background mode info, uid: %{public}d, abilityName: %{public}s", uid, abilityName.c_str());
    return INVALID_BGMODE;
}

bool CheckTaskParam(const sptr<ContinuousTaskParam> &taskParam)
{
    if (!taskParam) {
        BGTASK_LOGE("continuous task params is null!");
        return false;
    }

    if (taskParam->isNewApi_) {
        if (taskParam->wantAgent_ == nullptr || taskParam->abilityName_.empty()) {
            BGTASK_LOGE("continuous task params invalid!");
            return false;
        }
        if (taskParam->isByRequestObject_ && (taskParam->bgModeIds_.empty() || taskParam->bgSubModeIds_.empty())) {
            BGTASK_LOGE("request param modes or submodes is empty");
            return false;
        }
        if (taskParam->isBatchApi_ && taskParam->bgModeIds_.empty()) {
            BGTASK_LOGE("bgModeIds_ is empty");
            return false;
        }
    } else {
        if (taskParam->abilityName_.empty()) {
            BGTASK_LOGE("continuous task params invalid!");
            return false;
        }
        if (taskParam->isBatchApi_ && taskParam->bgModeIds_.empty()) {
            BGTASK_LOGE("bgModeIds_ is empty");
            return false;
        }
    }
    return true;
}

ErrCode BgContinuousTaskMgr::CheckBgmodeTypeForInner(uint32_t requestedBgModeId)
{
    if (requestedBgModeId == INVALID_BGMODE || requestedBgModeId >= BackgroundMode::END) {
        BGTASK_LOGE("requested background mode is not declared in config file!");
        return ERR_BGTASK_INVALID_BGMODE;
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::RequestBackgroundRunningForInner(const sptr<ContinuousTaskParamForInner> &taskParam)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }

    if (!taskParam) {
        BGTASK_LOGE("continuous task param is null!");
        return ERR_BGTASK_CHECK_TASK_PARAM;
    }
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    // webview sdk申请长时任务，上下文在应用。callkit sa 申请长时时，上下文在sa;
    if (!CheckPermissionForInner(taskParam, callingUid)) {
        BGTASK_LOGE("continuous task param uid %{public}d is invalid, real %{public}d", taskParam->uid_, callingUid);
        return ERR_BGTASK_CHECK_TASK_PARAM;
    }
    BGTASK_LOGI("continuous task param uid %{public}d, real %{public}d", taskParam->uid_, callingUid);
    if (taskParam->isStart_) {
        return StartBackgroundRunningForInner(taskParam, callingUid);
    }
    return StopBackgroundRunningForInner(taskParam, callingUid);
}

bool BgContinuousTaskMgr::CheckRenderPids(int32_t uid, const std::vector<uint32_t> &renderPids)
{
    int32_t size = static_cast<int32_t>(renderPids.size());
    if (size > 1) {
        BGTASK_LOGE("renderPid size > 1.");
        return false;
    }
    std::vector<AppExecFwk::RenderProcessInfo> renderProcessInfo;
    if (!AppMgrHelper::GetInstance()->GetAllRenderProcesses(renderProcessInfo)) {
        BGTASK_LOGE("get all render process fail.");
        return false;
    }
    if (renderProcessInfo.empty()) {
        BGTASK_LOGE("render process info is empty.");
        return false;
    }
    for (const auto renderPid : renderPids) {
        auto findPid = [renderPid, uid](const auto &target) {
            return static_cast<int32_t>(renderPid) == target.pid_ && uid == target.hostUid_;
        };
        auto findPidIter = find_if(renderProcessInfo.begin(), renderProcessInfo.end(), findPid);
        if (findPidIter == renderProcessInfo.end()) {
            BGTASK_LOGE("renderPid: %{public}d is invalid,", renderPid);
            return false;
        }
    }
    return true;
}

bool BgContinuousTaskMgr::CheckPermissionForInner(const sptr<ContinuousTaskParamForInner> &taskParam,
    int32_t callingUid)
{
    auto it = g_innerApiReqBgRunningConfig.find(callingUid);
    if (it != g_innerApiReqBgRunningConfig.end()) {
        if (it->second.bgModeId_ == taskParam->bgModeId_) {
            return true;
        }
    }

    if (callingUid == taskParam->uid_ && taskParam->bgModeId_ == BackgroundMode::AUDIO_PLAYBACK) {
        return true;
    }
    return false;
}

ErrCode BgContinuousTaskMgr::RequestGetContinuousTasksByUidForInner(int32_t uid,
    std::vector<std::shared_ptr<ContinuousTaskInfo>> &list)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    ErrCode result = ERR_OK;
    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::RequestGetContinuousTasksByUidForInner");
    handler_->PostSyncTask([this, uid, &list, &result]() {
        result = this->GetAllContinuousTasksInner(uid, list);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return result;
}

std::string BgContinuousTaskMgr::GetAbilityNamePid(
    const sptr<ContinuousTaskParamForInner> &taskParam, int32_t pid, int32_t callingUid)
{
    if (callingUid != taskParam->uid_ || taskParam->bgModeId_ != BackgroundMode::AUDIO_PLAYBACK) {
        return "Webview" + std::to_string(taskParam->bgModeId_);
    }
    std::vector<AAFwk::AbilityRunningInfo> infos;
    ErrCode result = AAFwk::AbilityManagerClient::GetInstance()->GetAbilityRunningInfos(infos);
    if (result != ERR_OK) {
        BGTASK_LOGE("GetAbilityRunningInfos failed");
        return "Webview" + std::to_string(taskParam->bgModeId_);
    }

    for (const auto &info : infos) {
        if (info.pid == pid && info.uid == taskParam->uid_) {
            std::string abilityName = info.ability.GetAbilityName();
            return abilityName;
        }
    }
    return "Webview" + std::to_string(taskParam->bgModeId_);
}

ErrCode BgContinuousTaskMgr::StartBackgroundRunningForInner(const sptr<ContinuousTaskParamForInner> &taskParam,
    const int32_t callingUid)
{
    BgTaskHiTraceChain traceChain(__func__);
    ErrCode result = ERR_OK;
    int32_t uid = taskParam->uid_;
    pid_t callingPid = IPCSkeleton::GetCallingPid();
    if (taskParam->GetPid() != 0) {
        callingPid = taskParam->GetPid();
    }
    uint64_t fullTokenId = IPCSkeleton::GetCallingFullTokenID();
    std::string bundleName = BundleManagerHelper::GetInstance()->GetClientBundleName(uid);
    std::string abilityName = GetAbilityNamePid(taskParam, callingPid, callingUid);
    int32_t userId = -1;

#ifdef HAS_OS_ACCOUNT_PART
    AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(uid, userId);
#else // HAS_OS_ACCOUNT_PART
    GetOsAccountIdFromUid(uid, userId);
#endif // HAS_OS_ACCOUNT_PART

    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>(bundleName,
        abilityName, uid, callingPid, taskParam->bgModeId_);
    continuousTaskRecord->isNewApi_ = true;
    continuousTaskRecord->isFromWebview_ = true;
    continuousTaskRecord->userId_ = userId;
    continuousTaskRecord->fullTokenId_ = fullTokenId;
    continuousTaskRecord->appIndex_ = taskParam->appIndex_;
    continuousTaskRecord->needNotificationForInnerApi_ = g_innerApiReqBgRunningConfig.count(callingUid) ?
        g_innerApiReqBgRunningConfig.at(callingUid).needNotification_ : false;
    if (callingUid == taskParam->uid_ && taskParam->bgModeId_ == BackgroundMode::AUDIO_PLAYBACK) {
        continuousTaskRecord->needNotificationForInnerApi_ = true;
        continuousTaskRecord->isFromComponent_ = true;
        if (!taskParam->renderPids_.empty() && CheckRenderPids(taskParam->uid_, taskParam->renderPids_)) {
            continuousTaskRecord->renderPids_ = taskParam->renderPids_;
        }
    }

    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::StartBackgroundRunningInner");
    handler_->PostSyncTask([this, continuousTaskRecord, &result]() mutable {
        result = this->StartBackgroundRunningInner(continuousTaskRecord);
        }, AppExecFwk::EventQueue::Priority::HIGH);

    return result;
}

ErrCode BgContinuousTaskMgr::StartBackgroundRunning(const sptr<ContinuousTaskParam> &taskParam)
{
    BgTaskHiTraceChain traceChain(__func__);
    if (!isSysReady_.load()) {
        return ERR_BGTASK_SYS_NOT_READY;
    }
    if (!CheckTaskParam(taskParam)) {
        return ERR_BGTASK_CHECK_TASK_PARAM;
    }
    if (taskParam->progressInfo_ != nullptr) {
        BGTASK_LOGD("appName %{public}s, progressInfo is ignore in startBackgroundRunning",
            taskParam->appName_.c_str());
        taskParam->progressInfo_ = nullptr;
    }
    ErrCode result = ERR_OK;
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    pid_t callingPid = IPCSkeleton::GetCallingPid();
    std::string bundleName = BundleManagerHelper::GetInstance()->GetClientBundleName(callingUid);
    int32_t userId = -1;
#ifdef HAS_OS_ACCOUNT_PART
    AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(callingUid, userId);
#else // HAS_OS_ACCOUNT_PART
    GetOsAccountIdFromUid(callingUid, userId);
#endif // HAS_OS_ACCOUNT_PART
    if (!BundleManagerHelper::GetInstance()->CheckPermission(BGMODE_PERMISSION)) {
        BGTASK_LOGE("background mode permission is not passed");
        return ERR_BGTASK_PERMISSION_DENIED;
    }
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>(bundleName,
        taskParam->abilityName_, callingUid, callingPid, taskParam->bgModeId_, taskParam->isBatchApi_,
        taskParam->bgModeIds_, taskParam->abilityId_);
    InitRecordParam(continuousTaskRecord, taskParam, userId);
    auto want = ParseWantAgent(taskParam, continuousTaskRecord);
    if (want != nullptr) {
        result = CheckSubMode(want, continuousTaskRecord);
        if (result != ERR_OK) {
            return result;
        }
    }
    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::StartBackgroundRunningInner");
    handler_->PostSyncTask([this, continuousTaskRecord, &result]() mutable {
        result = this->StartBackgroundRunningInner(continuousTaskRecord);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    taskParam->notificationId_ = continuousTaskRecord->GetNotificationId();
    taskParam->continuousTaskId_ = continuousTaskRecord->continuousTaskId_;
    return result;
}

ErrCode BgContinuousTaskMgr::StartContinuousTask(const sptr<ContinuousTaskParam> &taskParam)
{
    BgTaskHiTraceChain traceChain(__func__);
    if (!isSysReady_.load()) {
        return ERR_BGTASK_SYS_NOT_READY;
    }
    if (!CheckTaskParam(taskParam)) {
        return ERR_BGTASK_CHECK_TASK_PARAM;
    }
    if (taskParam->progressInfo_ != nullptr &&
        !CommonUtils::CheckExistMode(taskParam->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
        BGTASK_LOGD("appName %{public}s, without DATA_TRANSFER mode, ignore it",
            taskParam->appName_.c_str());
        taskParam->progressInfo_ = nullptr;
    }
    ErrCode result = ERR_OK;
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    pid_t callingPid = IPCSkeleton::GetCallingPid();
    std::string bundleName = BundleManagerHelper::GetInstance()->GetClientBundleName(callingUid);
    int32_t userId = -1;
#ifdef HAS_OS_ACCOUNT_PART
    AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(callingUid, userId);
#else // HAS_OS_ACCOUNT_PART
    GetOsAccountIdFromUid(callingUid, userId);
#endif // HAS_OS_ACCOUNT_PART
    if (!BundleManagerHelper::GetInstance()->CheckPermission(BGMODE_PERMISSION)) {
        BGTASK_LOGE("background mode permission is not passed");
        return ERR_BGTASK_PERMISSION_DENIED;
    }
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>(bundleName,
        taskParam->abilityName_, callingUid, callingPid, taskParam->bgModeId_, taskParam->isBatchApi_,
        taskParam->bgModeIds_, taskParam->abilityId_);
    InitRecordParam(continuousTaskRecord, taskParam, userId);
    continuousTaskRecord->isByStartContinuousTask_ = true;
    auto want = ParseWantAgent(taskParam, continuousTaskRecord);
    if (want != nullptr) {
        result = CheckSubMode(want, continuousTaskRecord);
        if (result != ERR_OK) {
            return result;
        }
    }
    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::StartContinuousTaskInner");
    handler_->PostSyncTask([this, continuousTaskRecord, &result]() mutable {
        result = this->StartBackgroundRunningInner(continuousTaskRecord);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    taskParam->continuousTaskId_ = continuousTaskRecord->continuousTaskId_;
    return result;
}

std::shared_ptr<AAFwk::Want> BgContinuousTaskMgr::ParseWantAgent(const sptr<ContinuousTaskParam> &taskParam,
    std::shared_ptr<ContinuousTaskRecord> &continuousTaskRecord)
{
    if (taskParam->wantAgent_ == nullptr || taskParam->wantAgent_->GetPendingWant() == nullptr) {
        return nullptr;
    }
    auto target = taskParam->wantAgent_->GetPendingWant()->GetTarget();
    auto want = taskParam->wantAgent_->GetPendingWant()->GetWant(target);
    if (want == nullptr) {
        return nullptr;
    }
    std::shared_ptr<WantAgentInfo> info = std::make_shared<WantAgentInfo>();
    info->bundleName_ = want->GetOperation().GetBundleName();
    info->abilityName_ = want->GetOperation().GetAbilityName();
    continuousTaskRecord->wantAgentInfo_ = info;
    return want;
}

void BgContinuousTaskMgr::InitRecordParam(std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord,
    const sptr<ContinuousTaskParam> &taskParam, int32_t userId)
{
    uint64_t fullTokenId = IPCSkeleton::GetCallingFullTokenID();
    uint64_t callingTokenId = IPCSkeleton::GetCallingTokenID();
    continuousTaskRecord->wantAgent_ = taskParam->wantAgent_;
    continuousTaskRecord->userId_ = userId;
    continuousTaskRecord->isNewApi_ = taskParam->isNewApi_;
    continuousTaskRecord->appName_ = taskParam->appName_;
    continuousTaskRecord->fullTokenId_ = fullTokenId;
    continuousTaskRecord->callingTokenId_ = callingTokenId;
    continuousTaskRecord->isSystem_ = BundleManagerHelper::GetInstance()->IsSystemApp(fullTokenId);
    continuousTaskRecord->bgSubModeIds_ = taskParam->bgSubModeIds_;
    continuousTaskRecord->isCombinedTaskNotification_ = taskParam->isCombinedTaskNotification_;
    continuousTaskRecord->combinedNotificationTaskId_ = taskParam->combinedNotificationTaskId_;
    continuousTaskRecord->isByRequestObject_ = taskParam->isByRequestObject_;
    continuousTaskRecord->appIndex_ = taskParam->appIndex_;
    continuousTaskRecord->progressInfo_ = taskParam->progressInfo_;
}

ErrCode BgContinuousTaskMgr::CheckSubMode(const std::shared_ptr<AAFwk::Want> want,
    std::shared_ptr<ContinuousTaskRecord> record)
{
    if (want->HasParameter(BG_TASK_SUB_MODE_TYPE)) {
        if (CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::BLUETOOTH_INTERACTION) &&
            want->GetIntParam(BG_TASK_SUB_MODE_TYPE, 0) == BackgroundSubMode::CAR_KEY && !record->isByRequestObject_) {
            record->bgSubModeIds_.push_back(BackgroundSubMode::CAR_KEY);
        } else {
            BGTASK_LOGE("subMode is invaild.");
            return ERR_BGTASK_CHECK_TASK_PARAM;
        }
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::UpdateBackgroundRunning(const sptr<ContinuousTaskParam> &taskParam)
{
    BgTaskHiTraceChain traceChain(__func__);
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    ErrCode result = CheckIsSysReadyAndPermission(callingUid);
    if (result != ERR_OK) {
        return result;
    }

    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::UpdateBackgroundRunningInner");
    if (taskParam->isByRequestObject_) {
        // 根据任务id更新
        handler_->PostSyncTask([this, callingUid, taskParam, &result]() {
            result = this->UpdateBackgroundRunningByTaskIdInner(callingUid, taskParam);
            }, AppExecFwk::EventQueue::Priority::HIGH);
    } else {
        std::string taskInfoMapKey = std::to_string(callingUid) + SEPARATOR + taskParam->abilityName_ + SEPARATOR +
            std::to_string(taskParam->abilityId_);
        auto self = shared_from_this();
        handler_->PostSyncTask([self, &taskInfoMapKey, &result, taskParam]() mutable {
            if (!self) {
                BGTASK_LOGE("self is null");
                result = ERR_BGTASK_SERVICE_INNER_ERROR;
                return;
            }
            result = self->UpdateBackgroundRunningInner(taskInfoMapKey, taskParam);
            }, AppExecFwk::EventQueue::Priority::HIGH);
    }
    return result;
}

ErrCode BgContinuousTaskMgr::UpdateTaskInfo(std::shared_ptr<ContinuousTaskRecord> record,
    const sptr<ContinuousTaskParam> &taskParam)
{
    ErrCode ret = UpdateTaskNotification(record, taskParam);
    if (ret != ERR_OK) {
        return ret;
    }
    if (record->suspendState_) {
        std::string taskInfoMapKey = std::to_string(record->uid_) + SEPARATOR + record->abilityName_ + SEPARATOR +
            std::to_string(record->abilityId_) + SEPARATOR + std::to_string(record->GetContinuousTaskId());
        HandleActiveContinuousTask(record->uid_, record->pid_, taskInfoMapKey);
    }
    BGTASK_LOGI("update continuous task success, taskId: %{public}d", record->GetContinuousTaskId());
    OnContinuousTaskChanged(record, ContinuousTaskEventTriggerType::TASK_UPDATE);
    taskParam->notificationId_ = record->GetNotificationId();
    taskParam->continuousTaskId_ = record->GetContinuousTaskId();
    return RefreshTaskRecord();
}

ErrCode BgContinuousTaskMgr::UpdateTaskNotification(std::shared_ptr<ContinuousTaskRecord> record,
    const sptr<ContinuousTaskParam> &taskParam)
{
    auto oldModes = record->bgModeIds_;
    auto oldSubModes = record->bgSubModeIds_;
    record->addBgModes_ = 0;
    std::string mainAbilityLabel = GetMainAbilityLabel(record->bundleName_, record->userId_);
    if (mainAbilityLabel == "") {
        BGTASK_LOGE("uid: %{public}d get main ability label or notification text fail.", record->uid_);
        return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
    }
    if (!record->isCombinedTaskNotification_) {
        record->bgModeId_ = taskParam->bgModeId_;
        record->bgModeIds_ = taskParam->bgModeIds_;
        record->bgSubModeIds_ = taskParam->bgSubModeIds_;
        record->addBgModes_ = CommonUtils::GetAddedModeNum(oldModes, taskParam->bgModeIds_);
    }
    record->wantAgent_ = taskParam->wantAgent_;
    if (record->wantAgent_ != nullptr && record->wantAgent_->GetPendingWant() != nullptr) {
        auto target = record->wantAgent_->GetPendingWant()->GetTarget();
        auto want = record->wantAgent_->GetPendingWant()->GetWant(target);
        if (want != nullptr) {
            std::shared_ptr<WantAgentInfo> info = std::make_shared<WantAgentInfo>();
            info->bundleName_ = want->GetOperation().GetBundleName();
            info->abilityName_ = want->GetOperation().GetAbilityName();
            record->wantAgentInfo_ = info;
        }
    }
    std::map<std::string, std::pair<std::string, std::string>> newPromptInfos;
    if (record->isCombinedTaskNotification_) {
        if (CommonUtils::CheckModesSame(oldModes, taskParam->bgModeIds_)) {
            newPromptInfos.emplace(record->notificationLabel_, std::make_pair(mainAbilityLabel, ""));
            return NotificationTools::GetInstance()->RefreshContinuousNotificationWantAndContext(bgTaskUid_,
                newPromptInfos, record);
        } else {
            return ERR_BGTASK_CONTINUOUS_UPDATE_FAIL_SAME_MODE_AND_MERGED;
        }
    } else {
        return UpdateNotificationByTask(oldModes, oldSubModes, record);
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::UpdateNotificationForAllDtMode(const std::vector<uint32_t> &oldModes,
    std::shared_ptr<ContinuousTaskRecord> record, const std::vector<uint32_t> &newModes,
    const std::vector<uint32_t> &newSubModes)
{
    ErrCode ret = ERR_OK;
    std::string notificationText {""};
    // 1、子通知类型一样时候。子通知也保持不变
    if (CommonUtils::CheckModesSame(oldModes, newModes)) {
        std::map<std::string, std::pair<std::string, std::string>> newPromptInfos;
        newPromptInfos.emplace(record->notificationLabel_, std::make_pair(record->appName_, ""));
        return NotificationTools::GetInstance()->RefreshContinuousNotificationWantAndContext(bgTaskUid_,
            newPromptInfos, record);
    }
    // 2、子通知类型不一致
    record->RemoveModeDataTransfer(newModes, newSubModes);
    ret = CheckNotificationText(notificationText, record);
    if (ret != ERR_OK) {
        return ret;
    }
    if (notificationText != "") {
        // 有子通知就更新，没有就新发
        ret = NotificationTools::GetInstance()->RefreshSubNotification(record->appName_,
            notificationText, bgTaskUid_, record);
        if (ret != ERR_OK) {
            return ret;
        }
    } else {
        // 新任务没有子通知，如果旧任务有就取消
        if (record->subNotificationId_ != -1 && record->subNotificationLabel_ != "") {
            ret = NotificationTools::GetInstance()->CancelNotification(record->subNotificationLabel_,
                record->subNotificationId_);
            if (ret != ERR_OK) {
                return ret;
            }
            record->subNotificationId_ = -1;
            record->subNotificationLabel_ = "";
        }
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::UpdateNotificationForOldHaveDtMode(const std::vector<uint32_t> &oldModes,
    std::shared_ptr<ContinuousTaskRecord> record)
{
    ErrCode ret = ERR_OK;
    // 取消旧任务的子通知
    if (record->subNotificationId_ != -1 && record->subNotificationLabel_ != "") {
        ret = NotificationTools::GetInstance()->CancelNotification(record->subNotificationLabel_,
            record->subNotificationId_);
        if (ret != ERR_OK) {
            return ret;
        }
        record->subNotificationId_ = -1;
        record->subNotificationLabel_ = "";
    }
    // 将旧任务的主通知更新为新任务的其他类型，因为主通知之前必定为DATA_TRANSFER
    std::string notificationText {""};
    ret = CheckNotificationText(notificationText, record);
    if (ret != ERR_OK) {
        return ret;
    }
    // 新任务类型存在跳过或不需要发送场景、取消主通知
    if (notificationText == "" && record->notificationId_ != -1 && record->notificationLabel_ != "") {
        ret = NotificationTools::GetInstance()->CancelNotification(record->notificationLabel_,
            record->notificationId_);
        if (ret != ERR_OK) {
            return ret;
        }
        record->notificationId_ = -1;
        record->notificationLabel_ = "";
    }
    // 否则补发更新主通知
    if (notificationText != "") {
        ret = NotificationTools::GetInstance()->PublishNotification(record,
            record->appName_, notificationText, bgTaskUid_);
        if (ret != ERR_OK) {
            return ret;
        }
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::UpdateNotificationForNewHaveDtMode(const std::vector<uint32_t> &oldModes,
    std::shared_ptr<ContinuousTaskRecord> record, const std::vector<uint32_t> &newModes,
    const std::vector<uint32_t> &newSubModes)
{
    ErrCode ret = ERR_OK;
    // 1、将旧任务的通知直接更新为DATA_TRANSFER类型，需考虑与实况、新接口互斥场景
    record->ResetModeDataTransfer();
    std::string notificationText {""};
    ret = CheckNotificationText(notificationText, record);
    if (ret != ERR_OK) {
        return ret;
    }
    if (notificationText != "") {
        ret = NotificationTools::GetInstance()->PublishNotification(record,
            record->appName_, notificationText, bgTaskUid_);
        if (ret != ERR_OK) {
            return ret;
        }
    }
    // 2、去除新任务的数据传输类型，将剩余类型发送子通知
    record->RemoveModeDataTransfer(newModes, newSubModes);
    std::string subNotificationText {""};
    ret = CheckNotificationText(subNotificationText, record);
    if (ret != ERR_OK) {
        return ret;
    }
    if (subNotificationText != "") {
        ret = NotificationTools::GetInstance()->RefreshSubNotification(record->appName_,
            subNotificationText, bgTaskUid_, record);
        if (ret != ERR_OK) {
            return ret;
        }
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::UpdateNotificationForNoDtMode(const std::vector<uint32_t> &oldModes,
    const std::vector<uint32_t> &oldSubModes, std::shared_ptr<ContinuousTaskRecord> record,
    const std::vector<uint32_t> &newModes)
{
    ErrCode ret = ERR_OK;
    if (CommonUtils::CheckModesSame(oldModes, newModes)) {
        std::map<std::string, std::pair<std::string, std::string>> newPromptInfos;
        newPromptInfos.emplace(record->notificationLabel_, std::make_pair(record->appName_, ""));
        if (CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::SPECIAL_SCENARIO_PROCESSING)) {
            if (CommonUtils::CheckModesSame(oldSubModes, record->bgSubModeIds_)) {
                return NotificationTools::GetInstance()->RefreshContinuousNotificationWantAndContext(bgTaskUid_,
                    newPromptInfos, record);
            }
        } else {
            return NotificationTools::GetInstance()->RefreshContinuousNotificationWantAndContext(bgTaskUid_,
                newPromptInfos, record);
        }
    }
    std::string notificationText {""};
    ret = CheckNotificationText(notificationText, record);
    if (ret != ERR_OK) {
        return ret;
    }
    if (notificationText != "") {
        ret = NotificationTools::GetInstance()->PublishNotification(record, record->appName_,
            notificationText, bgTaskUid_);
        if (ret != ERR_OK) {
            return ret;
        }
    } else {
        if (record->notificationId_ != -1 && record->notificationLabel_ != "") {
            ret = NotificationTools::GetInstance()->CancelNotification(record->notificationLabel_,
                record->notificationId_);
            if (ret == ERR_OK) {
                record->notificationId_ = -1;
                record->notificationLabel_ = "";
            }
        }
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::UpdateNotificationByTask(const std::vector<uint32_t> &oldModes,
    const std::vector<uint32_t> &oldSubModes, std::shared_ptr<ContinuousTaskRecord> record)
{
    const std::vector<uint32_t> newModes = record->bgModeIds_;
    const std::vector<uint32_t> newSubModes = record->bgSubModeIds_;
    uint32_t bgModeId = record->bgModeId_;
    bool oldTaskHaveDataTransfer = CommonUtils::CheckExistMode(oldModes, BackgroundMode::DATA_TRANSFER);
    bool newTaskHaveDataTransfer = CommonUtils::CheckExistMode(newModes, BackgroundMode::DATA_TRANSFER);
    ErrCode ret = ERR_OK;
    if (oldTaskHaveDataTransfer && newTaskHaveDataTransfer) {
        ret = UpdateNotificationForAllDtMode(oldModes, record, newModes, newSubModes);
        record->RecoverTaskMode(newModes, newSubModes, bgModeId);
        return ret;
    }
    if (!oldTaskHaveDataTransfer && !newTaskHaveDataTransfer) {
        return UpdateNotificationForNoDtMode(oldModes, oldSubModes, record, newModes);
    }
    if (!oldTaskHaveDataTransfer && newTaskHaveDataTransfer) {
        ret = UpdateNotificationForNewHaveDtMode(oldModes, record, newModes, newSubModes);
        record->RecoverTaskMode(newModes, newSubModes, bgModeId);
        return ret;
    }
    if (oldTaskHaveDataTransfer && !newTaskHaveDataTransfer) {
        return UpdateNotificationForOldHaveDtMode(oldModes, record);
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::CheckUpdateTypeNotAllowed(int32_t uid, const std::vector<uint32_t> &oldModes,
    const std::vector<uint32_t> &newModes)
{
    // 前台不拦截
    if (appOnForeground_.count(uid) != 0) {
        return ERR_OK;
    }
    // 不包含DATA_TRANSFER，支持更新
    if (!CommonUtils::CheckExistMode(oldModes, BackgroundMode::DATA_TRANSFER) &&
        !CommonUtils::CheckExistMode(newModes, BackgroundMode::DATA_TRANSFER)) {
        return ERR_OK;
    }
    if (CommonUtils::CheckExistMode(newModes, BackgroundMode::AUDIO_RECORDING) &&
        !CommonUtils::CheckExistMode(oldModes, BackgroundMode::AUDIO_RECORDING)) {
        BGTASK_LOGE("not allow add AUDIO_RECORDING on background.");
        return ERR_BGTASK_CONTINUOUS_UPDATE_TYPE_NOT_ALLOWED;
    }
    if (CommonUtils::CheckExistMode(newModes, BackgroundMode::LOCATION) &&
        !CommonUtils::CheckExistMode(oldModes, BackgroundMode::LOCATION)) {
        BGTASK_LOGE("not allow add LOCATION on background.");
        return ERR_BGTASK_CONTINUOUS_UPDATE_TYPE_NOT_ALLOWED;
    }
    if (CommonUtils::CheckExistMode(newModes, BackgroundMode::VOIP) &&
        !CommonUtils::CheckExistMode(oldModes, BackgroundMode::VOIP)) {
        BGTASK_LOGE("not allow add VOIP on background.");
        return ERR_BGTASK_CONTINUOUS_UPDATE_TYPE_NOT_ALLOWED;
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::UpdateBackgroundRunningByTaskIdInner(int32_t uid,
    const sptr<ContinuousTaskParam> &taskParam)
{
    GET_DISABLE_REQUEST_RESULT_RETURN(uid);
    int32_t continuousTaskId = taskParam->updateTaskId_;
    if (continuousTaskId < 0) {
        BGTASK_LOGE("update task fail, taskId: %{public}d", taskParam->updateTaskId_);
        return ERR_BGTASK_CONTINUOUS_TASKID_INVALID;
    }
    auto findTask = [continuousTaskId, uid](const auto &target) {
        return continuousTaskId == target.second->continuousTaskId_ && uid == target.second->uid_ &&
            target.second->isByRequestObject_;
    };
    auto findTaskIter = find_if(continuousTaskInfosMap_.begin(), continuousTaskInfosMap_.end(), findTask);
    if (findTaskIter == continuousTaskInfosMap_.end()) {
        BGTASK_LOGE("uid: %{public}d not have task, taskId: %{public}d", uid, continuousTaskId);
        return ERR_BGTASK_OBJECT_NOT_EXIST;
    }
    auto record = findTaskIter->second;
    uint32_t configuredBgMode = GetBackgroundModeInfo(uid, record->abilityName_);
    ErrCode ret = ERR_OK;
    for (auto it = taskParam->bgModeIds_.begin(); it != taskParam->bgModeIds_.end(); it++) {
        ret = CheckBgmodeType(configuredBgMode, *it, true, record);
        if (ret != ERR_OK) {
            BGTASK_LOGE("CheckBgmodeType error, mode: %{public}u, apply mode: %{public}u.", configuredBgMode, *it);
            return ret;
        }
    }
    ret = CheckUpdateTypeNotAllowed(uid, record->bgModeIds_, taskParam->bgModeIds_);
    if (ret != ERR_OK) {
        return ret;
    }
    if (taskParam->progressInfo_ != nullptr) {
        BGTASK_LOGE("not support progressInfo, taskId: %{public}d", continuousTaskId);
        return ERR_BGTASK_CONTINUOUS_PROGRESS_INFO_INVALID;
    }
    if (CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::SPECIAL_SCENARIO_PROCESSING) &&
        taskParam->isCombinedTaskNotification_) {
        BGTASK_LOGE("have mode: SPECIAL_SCENARIO_PROCESSING, not support merge, taskId: %{public}d",
            continuousTaskId);
        return ERR_BGTASK_CONTINUOUS_SPECIAL_SCENARIO_PROCESSING_NOT_MERGE_NOTIFICATION;
    }
    return UpdateTaskInfo(record, taskParam);
}

ErrCode BgContinuousTaskMgr::UpdateBackgroundRunningInner(const std::string &taskInfoMapKey,
    const sptr<ContinuousTaskParam> &taskParam)
{
    auto iter = continuousTaskInfosMap_.find(taskInfoMapKey);
    if (iter == continuousTaskInfosMap_.end()) {
        BGTASK_LOGW("continuous task is not exist: %{public}s, use start befor update", taskInfoMapKey.c_str());
        return ERR_BGTASK_OBJECT_NOT_EXIST;
    }

    auto continuousTaskRecord = iter->second;
    GET_DISABLE_REQUEST_RESULT_RETURN(continuousTaskRecord->GetUid());
    auto oldModes = continuousTaskRecord->bgModeIds_;

    BGTASK_LOGI("background task mode %{public}d, old modes: %{public}s, new modes %{public}s, isBatchApi %{public}d,"
        " abilityId %{public}d", continuousTaskRecord->bgModeId_,
        continuousTaskRecord->ToString(continuousTaskRecord->bgModeIds_).c_str(),
        continuousTaskRecord->ToString(taskParam->bgModeIds_).c_str(),
        continuousTaskRecord->isBatchApi_, continuousTaskRecord->abilityId_);
    // update continuoustask by same modes.
    if (CommonUtils::CheckModesSame(oldModes, taskParam->bgModeIds_)) {
        return ERR_OK;
    }
    if (!CommonUtils::CheckExistMode(taskParam->bgModeIds_, BackgroundMode::BLUETOOTH_INTERACTION) &&
        !continuousTaskRecord->bgSubModeIds_.empty()) {
        continuousTaskRecord->bgSubModeIds_.clear();
    }
    uint32_t configuredBgMode = GetBackgroundModeInfo(continuousTaskRecord->uid_, continuousTaskRecord->abilityName_);
    for (auto it =  taskParam->bgModeIds_.begin(); it != taskParam->bgModeIds_.end(); it++) {
        ErrCode ret = CheckBgmodeType(configuredBgMode, *it, true, continuousTaskRecord);
        if (ret != ERR_OK) {
            BGTASK_LOGE("CheckBgmodeType error, mode: %{public}u, apply mode: %{public}u.", configuredBgMode, *it);
            return ret;
        }
    }
    continuousTaskRecord->bgModeIds_ = taskParam->bgModeIds_;
    continuousTaskRecord->addBgModes_ = CommonUtils::GetAddedModeNum(oldModes, taskParam->bgModeIds_);
    continuousTaskRecord->isBatchApi_ = taskParam->isBatchApi_;

    // old and new task hava mode: DATA_TRANSFER, not update notification
    if (CommonUtils::CheckExistMode(oldModes, BackgroundMode::DATA_TRANSFER) &&
        CommonUtils::CheckExistMode(continuousTaskRecord->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
        BGTASK_LOGI("uid: %{public}d, bundleName: %{public}s, abilityId: %{public}d have same mode: DATA_TRANSFER",
            continuousTaskRecord->uid_, continuousTaskRecord->bundleName_.c_str(), continuousTaskRecord->abilityId_);
    } else {
        ErrCode ret = SendContinuousTaskNotification(continuousTaskRecord);
        if (ret != ERR_OK) {
            return ret;
        }
    }
    if (continuousTaskRecord->suspendState_) {
        HandleActiveContinuousTask(continuousTaskRecord->uid_, continuousTaskRecord->pid_, taskInfoMapKey);
    }
    OnContinuousTaskChanged(continuousTaskRecord, ContinuousTaskEventTriggerType::TASK_UPDATE);
    taskParam->notificationId_ = continuousTaskRecord->GetNotificationId();
    taskParam->continuousTaskId_ = continuousTaskRecord->GetContinuousTaskId();
    return RefreshTaskRecord();
}

ErrCode BgContinuousTaskMgr::UpdateDataTransferProgress(const sptr<DataTransferProgress> &progressInfo)
{
    BgTaskHiTraceChain traceChain(__func__);
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    ErrCode result = CheckIsSysReadyAndPermission(callingUid);
    if (result != ERR_OK) {
        return result;
    }

    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::UpdateDataTransferProgressInner");
    auto self = shared_from_this();
    handler_->PostSyncTask([self, callingUid, progressInfo, &result]() {
        if (!self) {
            BGTASK_LOGE("self is null");
            result = ERR_BGTASK_SERVICE_INNER_ERROR;
            return;
        }
        result = self->UpdateDataTransferProgressInner(callingUid, progressInfo);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return result;
}

ErrCode BgContinuousTaskMgr::UpdateDataTransferProgressInner(int32_t uid,
    const sptr<DataTransferProgress> &progressInfo)
{
    int32_t continuousTaskId = progressInfo->GetContinuousTaskId();
    if (continuousTaskId < 0) {
        BGTASK_LOGE("invalid taskId: %{public}d", continuousTaskId);
        return ERR_BGTASK_CONTINUOUS_PROGRESS_INFO_INVALID;
    }
    if (progressInfo->GetProgressInfo() == nullptr) {
        BGTASK_LOGE("progress info is invalid, taskId: %{public}d", continuousTaskId);
        return ERR_BGTASK_CONTINUOUS_PROGRESS_INFO_INVALID;
    }
    auto findTask = [continuousTaskId, uid](const auto &target) {
        if (!target.second) {
            return false;
        }
        return continuousTaskId == target.second->continuousTaskId_ && target.second->uid_ == uid;
    };
    auto iter = find_if(continuousTaskInfosMap_.begin(), continuousTaskInfosMap_.end(), findTask);
    if (iter == continuousTaskInfosMap_.end()) {
        BGTASK_LOGE("uid: %{public}d not have task, taskId: %{public}d", uid, continuousTaskId);
        return ERR_BGTASK_OBJECT_NOT_EXIST;
    }
    auto record = iter->second;
    if (!CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
        BGTASK_LOGE("task is not DATA_TRANSFER mode, taskId: %{public}d", continuousTaskId);
        return ERR_BGTASK_CONTINUOUS_NOT_DATA_TRANSFER;
    }
    if (progressInfo->GetWantAgent() != nullptr) {
        record->wantAgent_ = progressInfo->GetWantAgent();
    }
    record->progressInfo_ = progressInfo->GetProgressInfo();
    ErrCode ret = SendContinuousTaskNotification(record);
    if (ret != ERR_OK) {
        BGTASK_LOGE("update dataTransfer progress failed, taskId: %{public}d", continuousTaskId);
        return ret;
    }
    return RefreshTaskRecord();
}

ErrCode BgContinuousTaskMgr::CheckAbilityTaskNum(const std::shared_ptr<ContinuousTaskRecord> record)
{
    uint32_t taskNum = 0;
    int32_t abilityId = record->GetAbilityId();
    for (const auto &task : continuousTaskInfosMap_) {
        if (!task.second) {
            continue;
        }
        if (task.second->GetAbilityId() == abilityId && task.second->isByRequestObject_) {
            taskNum = taskNum + 1;
        }
    }
    if (taskNum >= ABILITY_TASK_MAX_NUM) {
        BGTASK_LOGE("abilityId: %{public}d have 10 tasks, can not apply continuous task", abilityId);
        return ERR_BGTASK_CONTINUOUS_NOT_APPLY_MAX_TASK;
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::AllowApplyContinuousTaskByRequestObject(
    const std::shared_ptr<ContinuousTaskRecord> record)
{
    // 申请数量是否超过10个
    ErrCode ret = CheckAbilityTaskNum(record);
    if (ret != ERR_OK) {
        return ret;
    }
    int32_t uid = record->GetUid();
    // 有progressInfo参数需要有DATA_TRANSFER类型，否则静默忽略
    if (record->progressInfo_ && !CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
        BGTASK_LOGI("uid: %{public}d, task is not DATA_TRANSFER mode, ignore progressInfo.", uid);
        record->progressInfo_ = nullptr;
    }
    // 需要豁免的情况：inner接口或应用在前台
    if (record->IsFromWebview() || appOnForeground_.count(uid) > 0) {
        return ERR_OK;
    }
    // 应用退后台前已申请过的类型，外加播音类型，audio类型USB设备
    std::vector<uint32_t> checkBgModeIds {};
    if (applyTaskOnForeground_.find(uid) != applyTaskOnForeground_.end()) {
        checkBgModeIds = applyTaskOnForeground_.at(uid);
    }
    if (BgtaskDataMgr::GetInstance()->CheckAudioUsbDeviceByUid(uid) &&
        !CommonUtils::CheckExistMode(checkBgModeIds, BackgroundMode::USB_CONNECTION)) {
        checkBgModeIds.push_back(BackgroundMode::USB_CONNECTION);
    }
    checkBgModeIds.push_back(BackgroundMode::AUDIO_PLAYBACK);
    if (CommonUtils::CheckApplyMode(record->bgModeIds_, checkBgModeIds)) {
        return ERR_OK;
    }
    // 查询前台应用
    std::set<int32_t> frontAppList {};
    std::vector<AppExecFwk::AppStateData> fgApps;
    if (AppMgrHelper::GetInstance()->GetForegroundApplications(fgApps)) {
        for (const auto &appStateData : fgApps) {
            if (appStateData.uid == uid) {
                return ERR_OK;
            }
        }
    }
    std::string bundleName = record->GetBundleName();
    BGTASK_LOGE("uid: %{public}d, bundleName: %{public}s check allow apply continuous task fail.",
        uid, bundleName.c_str());
    return ERR_BGTASK_CONTINUOUS_NOT_APPLY_ONBACKGROUND;
}

ErrCode BgContinuousTaskMgr::AllowApplyContinuousTask(const std::shared_ptr<ContinuousTaskRecord> record)
{
#ifdef GAME_PRE_LAUNCH_ENABLE
    if (DelayedSingleton<GamePreLaunchMgr>::GetInstance()->IsGamePreLaunchApp(record->GetUid())) {
        BGTASK_LOGE("uid: %{public}d is in pre-launch state, cannot apply continuous task", record->GetUid());
        return ERR_BGTASK_CONTINUOUS_NOT_APPLY_PRELOAD_STATE;
    }
#endif
    if (DelayedSingleton<BgtaskConfig>::GetInstance()->IsMaliciousAppConfig(record->bundleName_,
        record->bgModeIds_)) {
        BGTASK_LOGE("bundleName: %{public}s is malicious block", record->bundleName_.c_str());
        return ERR_BGTASK_MALICIOUS_CONTINUOUSTASK;
    }
    if (!record->isByRequestObject_) {
        return ERR_OK;
    }
    return AllowApplyContinuousTaskByRequestObject(record);
}

ErrCode BgContinuousTaskMgr::StartBackgroundRunningInner(std::shared_ptr<ContinuousTaskRecord> &continuousTaskRecord)
{
    GET_DISABLE_REQUEST_RESULT_RETURN(continuousTaskRecord->GetUid());
    ErrCode ret = AllowApplyContinuousTask(continuousTaskRecord);
    if (ret != ERR_OK) {
        return ret;
    }
    continuousTaskRecord->continuousTaskId_ = ++continuousTaskIdIndex_;
    std::string taskInfoMapKey = std::to_string(continuousTaskRecord->uid_) + SEPARATOR
        + continuousTaskRecord->abilityName_ + SEPARATOR + std::to_string(continuousTaskRecord->abilityId_);
    if (continuousTaskRecord->isByRequestObject_) {
        taskInfoMapKey = taskInfoMapKey + SEPARATOR + std::to_string(continuousTaskRecord->continuousTaskId_);
        ErrCode ret = CheckAbilityTaskNum(continuousTaskRecord);
        if (ret != ERR_OK) {
            return ret;
        }
    }
    auto existIter = continuousTaskInfosMap_.find(taskInfoMapKey);
    if (existIter != continuousTaskInfosMap_.end()) {
        if (existIter->second->suspendState_) {
            HandleActiveContinuousTask(continuousTaskRecord->uid_, continuousTaskRecord->pid_, taskInfoMapKey);
            return ERR_OK;
        }
        BGTASK_LOGD("continuous task is already exist: %{public}s", taskInfoMapKey.c_str());
        return ERR_BGTASK_OBJECT_EXISTS;
    }
    if (!continuousTaskRecord->isFromWebview_ || continuousTaskRecord->needNotificationForInnerApi_) {
        SetCachedBundleInfo(continuousTaskRecord);
    }
    return StartBackgroundRunningSubmit(continuousTaskRecord, taskInfoMapKey);
}

void BgContinuousTaskMgr::ReportXpowerHisysevent(
    const std::string &type, const std::shared_ptr<ContinuousTaskRecord> &continuousTaskRecord, int32_t ret)
{
    if (continuousTaskRecord == nullptr) {
        BGTASK_LOGE("ReportAnoamlyBgmodeToXpower failed!");
        return;
    }
    HiSysEventWrite(XPOWER_HISYSEVENT_DOMAIN,
        "ANOMALY_RUNNINGLOCK_OCCUPANCY", HiviewDFX::HiSysEvent::EventType::STATISTIC,
        "TYPE", type,
        "BUNDLE_NAME", continuousTaskRecord->bundleName_,
        "UID", continuousTaskRecord->uid_,
        "PID", continuousTaskRecord->pid_,
        "REASON", std::to_string(ret));
}

ErrCode BgContinuousTaskMgr::StartBackgroundRunningSubmit(std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord,
    std::string &taskInfoMapKey)
{
    ErrCode ret;
    if (continuousTaskRecord->isFromWebview_) {
        ret = CheckBgmodeTypeForInner(continuousTaskRecord->bgModeId_);
    } else {
        uint32_t configuredBgMode = GetBackgroundModeInfo(continuousTaskRecord->uid_,
            continuousTaskRecord->abilityName_);
        for (auto it = continuousTaskRecord->bgModeIds_.begin(); it != continuousTaskRecord->bgModeIds_.end(); it++) {
            ret = CheckBgmodeType(configuredBgMode, *it, continuousTaskRecord->isNewApi_, continuousTaskRecord);
            if (ret != ERR_OK) {
                BGTASK_LOGE("CheckBgmodeType invalid!");
                ReportXpowerHisysevent("BGMODE_TYPE_MATCHING_FAILED", continuousTaskRecord, ret);
                return ret;
            }
        }
    }
    bool sendNotification = true;
    ret = CheckCombinedTaskNotification(continuousTaskRecord, sendNotification);
    if (ret != ERR_OK) {
        return ret;
    }
    if ((!continuousTaskRecord->isFromWebview_ || continuousTaskRecord->needNotificationForInnerApi_) &&
        sendNotification) {
        if (continuousTaskRecord->isByRequestObject_ && continuousTaskRecord->bgModeIds_.size() > 1 &&
            CommonUtils::CheckExistMode(continuousTaskRecord->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
            ret = SendLiveViewAndOtherNotification(continuousTaskRecord);
        } else {
            ret = SendContinuousTaskNotification(continuousTaskRecord, true);
        }
        if (ret != ERR_OK) {
            BGTASK_LOGE("publish error");
            return ret;
        }
    }
    BGTASK_LOGI("background task mode: %{public}u, modes %{public}s, isBatchApi %{public}d, uid %{public}d, "
        "abilityId %{public}d, continuousTaskId: %{public}d", continuousTaskRecord->bgModeId_,
        continuousTaskRecord->ToString(continuousTaskRecord->bgModeIds_).c_str(),
        continuousTaskRecord->isBatchApi_, continuousTaskRecord->uid_, continuousTaskRecord->abilityId_,
        continuousTaskRecord->continuousTaskId_);
    continuousTaskInfosMap_.emplace(taskInfoMapKey, continuousTaskRecord);
    OnContinuousTaskChanged(continuousTaskRecord, ContinuousTaskEventTriggerType::TASK_START);
    return RefreshTaskRecord();
}

ErrCode BgContinuousTaskMgr::CheckCombinedTaskNotification(std::shared_ptr<ContinuousTaskRecord> &recordParam,
    bool &sendNotification)
{
    // 无需合并，新申请
    int32_t mergeNotificationTaskId = recordParam->combinedNotificationTaskId_;
    if (recordParam->isByRequestObject_) {
        if (recordParam->isCombinedTaskNotification_) {
            if (CommonUtils::CheckExistMode(recordParam->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
                BGTASK_LOGE("background task mode: DATA_TRANSFER not support merge, taskId: %{public}d",
                    mergeNotificationTaskId);
                return ERR_BGTASK_CONTINUOUS_DATA_TRANSFER_NOT_MERGE_NOTIFICATION;
            }
            if (CommonUtils::CheckExistMode(recordParam->bgModeIds_, BackgroundMode::SPECIAL_SCENARIO_PROCESSING)) {
                BGTASK_LOGE("background task mode: SPECIAL_SCENARIO_PROCESSING not support merge, taskId: %{public}d",
                    mergeNotificationTaskId);
                return ERR_BGTASK_CONTINUOUS_SPECIAL_SCENARIO_PROCESSING_NOT_MERGE_NOTIFICATION;
            }
        }
        if (mergeNotificationTaskId == -1) {
            sendNotification = true;
            return ERR_OK;
        } else if (!recordParam->isCombinedTaskNotification_) {
            BGTASK_LOGE("current task not support merge, uid: %{public}d", recordParam->uid_);
            return ERR_BGTASK_CONTINUOUS_NOT_MERGE_CURRENTTASK_COMBINED_FALSE;
        }
    } else {
        sendNotification = true;
        return ERR_OK;
    }
    return DetermineMatchCombinedTaskNotifacation(recordParam, sendNotification);
}

ErrCode BgContinuousTaskMgr::DetermineMatchCombinedTaskNotifacation(std::shared_ptr<ContinuousTaskRecord> recordParam,
    bool &sendNotification)
{
    int32_t mergeNotificationTaskId = recordParam->combinedNotificationTaskId_;
    ErrCode ret = ERR_BGTASK_CONTINUOUS_TASKID_INVALID;
    for (const auto &record : continuousTaskInfosMap_) {
        if (!record.second) {
            BGTASK_LOGE("current task is null");
            continue;
        }
        if (record.second->uid_ != recordParam->uid_) {
            BGTASK_LOGE("current task uid not equal, task uid: %{public}d, param uid: %{public}d", record.second->uid_,
                recordParam->uid_);
            continue;
        }
        if (record.second->GetContinuousTaskId() != mergeNotificationTaskId) {
            BGTASK_LOGE("task id is not equal, task id: %{public}d, param combined task id: %{public}d",
                record.second->GetContinuousTaskId(), mergeNotificationTaskId);
            continue;
        }
        if (!record.second->isCombinedTaskNotification_) {
            BGTASK_LOGE("continuous task not support merge, taskId: %{public}d", mergeNotificationTaskId);
            return ERR_BGTASK_CONTINUOUS_NOT_MERGE_COMBINED_FALSE;
        }
        if (record.second->GetNotificationId() == -1) {
            BGTASK_LOGE("continuous task notification not exist, taskId: %{public}d", mergeNotificationTaskId);
            return ERR_BGTASK_CONTINUOUS_NOT_MERGE_NOTIFICATION_NOT_EXIST;
        }
        if (!CommonUtils::CheckModesSame(record.second->bgModeIds_, recordParam->bgModeIds_)) {
            BGTASK_LOGE("background task modes mismatch, taskId: %{public}d", mergeNotificationTaskId);
            return ERR_BGTASK_CONTINUOUS_MODE_OR_SUBMODE_TYPE_MISMATCH;
        }
        if (!CommonUtils::CheckModesSame(record.second->bgSubModeIds_, recordParam->bgSubModeIds_)) {
            BGTASK_LOGE("background task submodes mismatch, taskId: %{public}d", mergeNotificationTaskId);
            return ERR_BGTASK_CONTINUOUS_MODE_OR_SUBMODE_TYPE_MISMATCH;
        } else {
            sendNotification = false;
            recordParam->notificationId_ = record.second->GetNotificationId();
            recordParam->notificationLabel_ = record.second->GetNotificationLabel();
            record.second->combinedNotificationTaskId_ = mergeNotificationTaskId;
            return ERR_OK;
        }
    }
    return ret;
}

uint32_t GetBgModeNameIndex(uint32_t bgModeId, bool isNewApi)
{
    if (!isNewApi) {
        return BGMODE_NUMS - 1;
    } else {
        return bgModeId - 1;
    }
}

void BgContinuousTaskMgr::SendAvsessionNotification(std::shared_ptr<ContinuousTaskRecord> record)
{
    int32_t continuousTaskId = record->continuousTaskId_;
    int32_t uid = record->uid_;
    auto findTask = [continuousTaskId](const auto &target) {
        return continuousTaskId == target.second->continuousTaskId_;
    };
    auto findTaskIter = find_if(continuousTaskInfosMap_.begin(), continuousTaskInfosMap_.end(),
        findTask);
    if (findTaskIter == continuousTaskInfosMap_.end()) {
        return;
    }
    auto iter = avSessionNotification_.find(uid);
    bool isPublish = (iter != avSessionNotification_.end()) ? iter->second : false;
    if (isPublish) {
        return;
    }
    std::string appName {""};
    if (cachedBundleInfos_.find(uid) != cachedBundleInfos_.end()) {
        appName = cachedBundleInfos_.at(uid).appName_;
    }
    if (appName.empty()) {
        return;
    }
    std::string notificationText {""};
    bool isPlayingAudio = BgtaskDataMgr::GetInstance()->CheckAppIsPlaying(uid);
    if (!isPlayingAudio && startingTaskText_.size() > 0) {
        notificationText += startingTaskText_[0];
        record->audioPlayState_ = false;
    } else {
        uint32_t index = GetBgModeNameIndex(BackgroundMode::AUDIO_PLAYBACK, record->isNewApi_);
        if (index < continuousTaskText_.size()) {
            notificationText += continuousTaskText_.at(index);
        }
    }
    if (notificationText != "") {
        ErrCode ret = NotificationTools::GetInstance()->PublishNotification(
            record, appName, notificationText, bgTaskUid_);
        if (ret == ERR_OK) {
            RefreshTaskRecord();
        }
    }
}

void BgContinuousTaskMgr::InitAvsessionNotification(std::shared_ptr<ContinuousTaskRecord> record)
{
    auto iter = avSessionNotification_.find(record->uid_);
    bool isPublish = (iter != avSessionNotification_.end()) ? iter->second : false;
    if (isPublish) {
        return;
    }
    int32_t uid = record->GetUid();
    if (appOnForeground_.count(uid) == 0) {
        // 后台申请的延迟5s发送
        auto task = [weak = weak_from_this(), record]() {
            auto self = weak.lock();
            if (self) {
                self->SendAvsessionNotification(record);
            }
        };
        handler_->PostTask(task, NOTIFY_AVSESSION_DELAY_TIME);
    }
}

ErrCode BgContinuousTaskMgr::SendContinuousTaskNotification(
    std::shared_ptr<ContinuousTaskRecord> &continuousTaskRecord, bool isApiTrigger)
{
    BgTaskHiTraceChain traceChain(__func__);
    if (continuousTaskText_.empty()) {
        BGTASK_LOGE("get notification prompt info failed, continuousTaskText_ is empty");
        return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
    }
    if (isApiTrigger && continuousTaskRecord->isByRequestObject_ && continuousTaskRecord->bgModeIds_.size() == 1 &&
        CommonUtils::CheckExistMode(continuousTaskRecord->bgSubModeIds_,
        BackgroundTaskSubmode::SUBMODE_AVSESSION_AUDIO_PLAYBACK)) {
        InitAvsessionNotification(continuousTaskRecord);
        return ERR_OK;
    }
    std::string appName {""};
    if (cachedBundleInfos_.find(continuousTaskRecord->uid_) != cachedBundleInfos_.end()) {
        appName = cachedBundleInfos_.at(continuousTaskRecord->uid_).appName_;
    }
    if (appName.empty()) {
        BGTASK_LOGE("appName is empty");
        return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
    }

    std::string notificationText {""};
    ErrCode ret = CheckNotificationText(notificationText, continuousTaskRecord);
    if (ret != ERR_OK) {
        return ret;
    }
    if (notificationText.empty()) {
        if (continuousTaskRecord->GetNotificationId() != -1) {
            NotificationTools::GetInstance()->CancelNotification(
                continuousTaskRecord->GetNotificationLabel(), continuousTaskRecord->GetNotificationId());
            continuousTaskRecord->notificationId_ = -1;
        }
        return ERR_OK;
    }
    BGTASK_LOGD("notificationText %{public}s", notificationText.c_str());
    auto iter = avSessionNotification_.find(continuousTaskRecord->uid_);
    bool isPublish = (iter != avSessionNotification_.end()) ? iter->second : false;
    if (continuousTaskRecord->bgModeIds_.size() == 1 &&
        continuousTaskRecord->bgModeIds_[0] == BackgroundMode::AUDIO_PLAYBACK) {
        if (isPublish) {
            return ERR_OK;
        }
    }
    return NotificationTools::GetInstance()->PublishNotification(continuousTaskRecord,
        appName, notificationText, bgTaskUid_);
}

void BgContinuousTaskMgr::FilterNotificationMode(const std::shared_ptr<ContinuousTaskRecord> record,
    std::vector<uint32_t> &checkModes)
{
    std::vector<uint32_t> modesValue = record->bgModeIds_;
    std::vector<uint32_t> subModesValue = record->bgSubModeIds_;
    if (CommonUtils::CheckExistMode(modesValue, BackgroundMode::BLUETOOTH_INTERACTION) &&
        CommonUtils::CheckExistMode(subModesValue, BackgroundSubMode::CAR_KEY)) {
        auto carKeyIter = std::find(subModesValue.begin(), subModesValue.end(), BackgroundSubMode::CAR_KEY);
        subModesValue.erase(carKeyIter);
        auto blueIter = std::find(modesValue.begin(), modesValue.end(), BackgroundMode::BLUETOOTH_INTERACTION);
        modesValue.erase(blueIter);
    }
    auto iter = avSessionNotification_.find(record->uid_);
    bool isPublish = (iter != avSessionNotification_.end()) ? iter->second : false;
    for (const auto mode : modesValue) {
        if ((mode == BackgroundMode::AUDIO_PLAYBACK && isPublish) || ((mode == BackgroundMode::VOIP ||
            mode == BackgroundMode::AUDIO_RECORDING) && record->IsSystem())) {
            BGTASK_LOGI("uid: %{public}d, bundleName: %{public}s skip mode: %{public}d.", record->uid_,
                record->bundleName_.c_str(), mode);
            continue;
        }
        checkModes.push_back(mode);
    }
    CommonUtils::SortMode(checkModes);
}

ErrCode BgContinuousTaskMgr::CheckNotificationText(std::string &notificationText,
    const std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord, bool skipLiveViewCheck)
{
    if (!skipLiveViewCheck && CheckLiveViewInfo(continuousTaskRecord)) {
        BGTASK_LOGI("LiveView Notification isPublish. uid: %{public}d", continuousTaskRecord->uid_);
        return ERR_OK;
    }
    // 特殊类型
    if (CommonUtils::CheckExistMode(continuousTaskRecord->bgModeIds_, BackgroundMode::SPECIAL_SCENARIO_PROCESSING)) {
        return CheckSpecialNotificationText(notificationText, continuousTaskRecord,
            BackgroundMode::SPECIAL_SCENARIO_PROCESSING);
    }
    // 单独处理蓝牙车钥匙，因为该类型，通知文案与其他不一致
    std::string mergeBlueNotificationText {""};
    if (CommonUtils::CheckExistMode(continuousTaskRecord->bgModeIds_, BackgroundMode::BLUETOOTH_INTERACTION) &&
        CommonUtils::CheckExistMode(continuousTaskRecord->bgSubModeIds_, BackgroundSubMode::CAR_KEY)) {
        uint32_t index = BackgroundSubMode::CAR_KEY - 1;
        if (index < continuousTaskSubText_.size()) {
            mergeBlueNotificationText += continuousTaskSubText_.at(index);
            mergeBlueNotificationText += "\n";
        } else {
            return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
        }
    }
    std::vector<uint32_t> checkModes;
    // 过滤需要发送通知的长时任务类型，去除不需发送的，最多发送3个，优先数据传输、录制、定位
    FilterNotificationMode(continuousTaskRecord, checkModes);
    if (checkModes.empty()) {
        notificationText += mergeBlueNotificationText;
        return ERR_OK;
    }
    if (checkModes.size() == 1) {
        return SingleModeNotificationText(notificationText, checkModes, mergeBlueNotificationText,
            continuousTaskRecord);
    }
    ErrCode ret = MergeNotificationText(notificationText, checkModes, mergeBlueNotificationText);
    if (ret != ERR_OK) {
        return ret;
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::SingleModeNotificationText(std::string &notificationText,
    const std::vector<uint32_t> &checkModes, const std::string &mergeBlueNotificationText,
    const std::shared_ptr<ContinuousTaskRecord> record)
{
    if (!CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::BLUETOOTH_INTERACTION) &&
        CommonUtils::CheckExistMode(checkModes, BackgroundMode::AUDIO_PLAYBACK)) {
        // 只有播音类型，且播音类型要发通知
        bool isPlayingAudio = BgtaskDataMgr::GetInstance()->CheckAppIsPlaying(record->uid_);
        if (!isPlayingAudio && startingTaskText_.size() > 0) {
            // 此时应用未播音
            notificationText += startingTaskText_[0];
            record->audioPlayState_ = false;
            BGTASK_LOGI("uid: %{public}d, bundleName: %{public}s is not playing audio.",
                record->uid_, record->bundleName_.c_str());
            return ERR_OK;
        }
    }
    uint32_t index = GetBgModeNameIndex(checkModes[0], record->isNewApi_);
    if (index < continuousTaskText_.size()) {
        if (mergeBlueNotificationText != "") {
            notificationText += mergeBlueNotificationText;
        }
        notificationText += continuousTaskText_.at(index);
        notificationText += "\n";
        return ERR_OK;
    } else {
        BGTASK_LOGE("index is invalid");
        return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::MergeNotificationText(std::string &notificationText,
    const std::vector<uint32_t> &checkModes, const std::string &mergeBlueNotificationText)
{
    std::vector<std::tuple<Global::Resource::ResourceManager::NapiValueType, std::string>> jsParams;
    for (const auto mode : checkModes) {
        if (modeForNotificationText_.count(mode) == 0) {
            BGTASK_LOGE("mode: %{public}d is invalid, no have notification text.", mode);
            return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
        }
        std::string modeText = modeForNotificationText_.at(mode).second;
        if (modeText == "") {
            BGTASK_LOGE("mode: %{public}d is invalid, notification text is empty.", mode);
            return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
        }
        jsParams.emplace_back(Global::Resource::ResourceManager::NapiValueType::NAPI_STRING, modeText);
        if (jsParams.size() == MAX_NOTIFICATION_TEXT_TYPE) {
            break;
        }
    }
    ErrCode ret = FormatNotificationText(notificationText, checkModes, mergeBlueNotificationText, jsParams);
    if (ret != ERR_OK) {
        return ret;
    }
    return ERR_OK;
}

WEAK_FUNC ErrCode BgContinuousTaskMgr::FormatNotificationText(std::string &notificationText,
    const std::vector<uint32_t> &checkModes, const std::string &mergeBlueNotificationText,
    std::vector<std::tuple<Global::Resource::ResourceManager::NapiValueType, std::string>> &jsParams)
{
    AppExecFwk::BundleInfo bundleInfo;
    if (!BundleManagerHelper::GetInstance()->GetBundleInfo(BG_TASK_RES_BUNDLE_NAME,
        AppExecFwk::BundleFlag::GET_BUNDLE_WITH_ABILITIES, bundleInfo)) {
        BGTASK_LOGE("get bundleName bundleInfo: %{public}s bundle info failed.", BG_TASK_RES_BUNDLE_NAME);
        return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
    }
    auto resourceManager = GetBundleResMgr(bundleInfo);
    if (resourceManager == nullptr) {
        BGTASK_LOGE("resourceManager is null.");
        return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
    }
    std::string notificationFormatType {""};
    if (checkModes.size() == MAX_NOTIFICATION_TEXT_TYPE - 1) {
        // 双类型通知
        notificationFormatType = g_taskNotificationResNames[0];
    } else if (checkModes.size() == MAX_NOTIFICATION_TEXT_TYPE) {
        // 三类型通知
        notificationFormatType = g_taskNotificationResNames[1];
    } else if (checkModes.size() > MAX_NOTIFICATION_TEXT_TYPE) {
        // 超三类型通知
        notificationFormatType = g_taskNotificationResNames[MAX_NOTIFICATION_TEXT_TYPE - 1];
    }
    std::string notificationMergeText {""};
    resourceManager->GetStringFormatByName(notificationFormatType.c_str(), notificationMergeText, jsParams);
    if (notificationMergeText.empty()) {
        BGTASK_LOGE("get merge notification title text failed!");
        return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
    }
    notificationText = mergeBlueNotificationText + notificationMergeText;
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::CheckSpecialNotificationText(std::string &notificationText,
    const std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord, uint32_t mode)
{
    if (continuousTaskSubText_.empty()) {
        BGTASK_LOGE("get subMode notification prompt info failed, continuousTaskSubText_ is empty");
        return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
    }
    if (CommonUtils::CheckExistMode(continuousTaskRecord->bgSubModeIds_,
        BackgroundTaskSubmode::SUBMODE_MEDIA_PROCESS_NORMAL_NOTIFICATION)) {
        if (NOTIFICATION_TEXT_MEDIA_PROCESS_INDEX < continuousTaskSubText_.size()) {
            notificationText += continuousTaskSubText_.at(NOTIFICATION_TEXT_MEDIA_PROCESS_INDEX);
            notificationText += "\n";
            return ERR_OK;
        }
    }
    if (CommonUtils::CheckExistMode(continuousTaskRecord->bgSubModeIds_,
        BackgroundTaskSubmode::SUBMODE_VIDEO_BROADCAST_NORMAL_NOTIFICATION)) {
        if (NOTIFICATION_TEXT_VIDEO_BROADCAST_INDEX < continuousTaskSubText_.size()) {
            notificationText += continuousTaskSubText_.at(NOTIFICATION_TEXT_VIDEO_BROADCAST_INDEX);
            notificationText += "\n";
            return ERR_OK;
        }
    }
    if (CommonUtils::CheckExistMode(continuousTaskRecord->bgSubModeIds_,
        BackgroundTaskSubmode::SUBMODE_WORK_OUT_NORMAL_NOTIFICATION)) {
        if (NOTIFICATION_TEXT_WORK_OUT_INDEX < continuousTaskSubText_.size()) {
            notificationText += continuousTaskSubText_.at(NOTIFICATION_TEXT_WORK_OUT_INDEX);
            notificationText += "\n";
            return ERR_OK;
        }
    }
    BGTASK_LOGE("sub index is invalid");
    return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
}

ErrCode BgContinuousTaskMgr::StopBackgroundRunningForInner(
    const sptr<ContinuousTaskParamForInner> &taskParam, int32_t callingUid)
{
    ErrCode result = ERR_OK;
    int32_t uid = taskParam->uid_;
    int32_t abilityId = taskParam->abilityId_;
    pid_t callingPid = IPCSkeleton::GetCallingPid();
    if (taskParam->GetPid() != 0) {
        callingPid = taskParam->GetPid();
    }
    std::string abilityName = GetAbilityNamePid(taskParam, callingPid, callingUid);
    
    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::StopBackgroundRunningInner");
    handler_->PostSyncTask([this, uid, abilityName, abilityId, &result]() {
        result = this->StopBackgroundRunningInner(uid, abilityName, abilityId);
        }, AppExecFwk::EventQueue::Priority::HIGH);

    return result;
}

ErrCode BgContinuousTaskMgr::StopBackgroundRunning(const std::string &abilityName, int32_t abilityId,
    int32_t continuousTaskId)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    if (abilityName.empty()) {
        BGTASK_LOGE("abilityName is empty!");
        return ERR_BGTASK_INVALID_PARAM;
    }
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    ErrCode result = ERR_OK;
    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::StopBackgroundRunningInner");
    handler_->PostSyncTask([this, callingUid, abilityName, abilityId, continuousTaskId, &result]() {
        result = this->StopBackgroundRunningInner(callingUid, abilityName, abilityId, continuousTaskId);
        }, AppExecFwk::EventQueue::Priority::HIGH);

    return result;
}

ErrCode BgContinuousTaskMgr::StopBackgroundRunningInner(int32_t uid, const std::string &abilityName,
    int32_t abilityId, int32_t continuousTaskId)
{
    BgTaskHiTraceChain traceChain(__func__);
    if (continuousTaskId != -1) {
        // 新接口取消
        auto findTask = [continuousTaskId, uid](const auto &target) {
            return continuousTaskId == target.second->continuousTaskId_ && uid == target.second->uid_;
        };
        auto findTaskIter = find_if(continuousTaskInfosMap_.begin(), continuousTaskInfosMap_.end(),
            findTask);
        if (findTaskIter == continuousTaskInfosMap_.end()) {
            BGTASK_LOGE("uid: %{public}d not have task, taskId: %{public}d", uid, continuousTaskId);
            return ERR_BGTASK_OBJECT_NOT_EXIST;
        }
        return StopBackgroundRunningByTask(findTaskIter->second);
    } else {
        auto findTask = [uid, abilityName, abilityId](const auto &target) {
            return uid == target.second->uid_ && abilityName == target.second->abilityName_
                && abilityId == target.second->abilityId_;
        };
        auto findTaskIter = find_if(continuousTaskInfosMap_.begin(), continuousTaskInfosMap_.end(),
            findTask);
        if (findTaskIter == continuousTaskInfosMap_.end()) {
            BGTASK_LOGE("uid: %{public}d not have task", uid);
            return ERR_BGTASK_OBJECT_NOT_EXIST;
        }
        BGTASK_LOGI("uid: %{public}d stop continuous task by interface", uid);
        return StopBackgroundRunningByContext(uid, abilityName, abilityId);
    }
}

ErrCode BgContinuousTaskMgr::StopBackgroundRunningByContext(int32_t uid, const std::string &abilityName,
    int32_t abilityId)
{
    std::vector<std::shared_ptr<ContinuousTaskRecord>> tasklist {};
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        if (iter->second->uid_ == uid && iter->second->abilityName_ == abilityName &&
            iter->second->abilityId_ == abilityId) {
            auto record = iter->second;
            tasklist.push_back(record);
        }
        iter++;
    }
    ErrCode ret = ERR_OK;
    for (const auto &record : tasklist) {
        ret = StopBackgroundRunningByTask(record);
        if (ret != ERR_OK) {
            return ret;
        }
    }
    return ret;
}

ErrCode BgContinuousTaskMgr::StopBackgroundRunningByTask(const std::shared_ptr<ContinuousTaskRecord> &task)
{
    if (!task) {
        BGTASK_LOGE("task is null");
        return ERR_BGTASK_CHECK_TASK_PARAM;
    }
    int32_t continuousTaskId = task->GetContinuousTaskId();
    auto findTask = [continuousTaskId](const auto &target) {
        return continuousTaskId == target.second->continuousTaskId_;
    };
    auto findTaskIter = find_if(continuousTaskInfosMap_.begin(), continuousTaskInfosMap_.end(), findTask);
    if (findTaskIter == continuousTaskInfosMap_.end()) {
        BGTASK_LOGE("no have task, taskId: %{public}d", continuousTaskId);
        return ERR_BGTASK_OBJECT_EXISTS;
    }
    auto record = findTaskIter->second;
    OnContinuousTaskChanged(record, ContinuousTaskEventTriggerType::TASK_CANCEL);
    BGTASK_LOGI("remove continuous task success, taskId: %{public}d", continuousTaskId);
    continuousTaskInfosMap_.erase(findTaskIter);
    auto result = CancelNotification(record);
    HandleAppContinuousTaskStop(record->uid_);
    RefreshTaskRecord();
    return result;
}

ErrCode BgContinuousTaskMgr::GetAllContinuousTasks(std::vector<std::shared_ptr<ContinuousTaskInfo>> &list)
{
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    ErrCode result = CheckIsSysReadyAndPermission(callingUid);
    if (result != ERR_OK) {
        return result;
    }
    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::GetAllContinuousTasks");
    handler_->PostSyncTask([this, callingUid, &list, &result]() {
        result = this->GetAllContinuousTasksInner(callingUid, list);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return result;
}

ErrCode BgContinuousTaskMgr::GetAllContinuousTasks(
    std::vector<std::shared_ptr<ContinuousTaskInfo>> &list, bool includeSuspended)
{
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    ErrCode result = CheckIsSysReadyAndPermission(callingUid);
    if (result != ERR_OK) {
        return result;
    }
    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::GetAllContinuousTasksIncludeSuspended");
    handler_->PostSyncTask([this, callingUid, &list, &result, includeSuspended]() {
        result = this->GetAllContinuousTasksInner(callingUid, list, includeSuspended);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return result;
}

ErrCode BgContinuousTaskMgr::CheckIsSysReadyAndPermission(int32_t callingUid)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    if (!BundleManagerHelper::GetInstance()->CheckPermission(BGMODE_PERMISSION)) {
        BGTASK_LOGE("uid: %{public}d no have permission", callingUid);
        return ERR_BGTASK_PERMISSION_DENIED;
    }
    if (callingUid < 0) {
        BGTASK_LOGE("param callingUid: %{public}d is invaild", callingUid);
        return ERR_BGTASK_INVALID_UID;
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::GetAllContinuousTasksInner(int32_t uid,
    std::vector<std::shared_ptr<ContinuousTaskInfo>> &list, bool includeSuspended, bool exemptUid)
{
    if (continuousTaskInfosMap_.empty()) {
        return ERR_OK;
    }
    BGTASK_LOGD("GetAllContinuousTasksInner, includeSuspended: %{public}d", includeSuspended);
    for (const auto &record : continuousTaskInfosMap_) {
        if (!record.second) {
            continue;
        }
        if (!exemptUid && record.second->uid_ != uid) {
            continue;
        }
        if (!includeSuspended && record.second->suspendState_) {
            continue;
        }
        std::string wantAgentBundleName {"NULL"};
        std::string wantAgentAbilityName {"NULL"};
        if (record.second->wantAgentInfo_ != nullptr) {
            wantAgentBundleName = record.second->wantAgentInfo_->bundleName_;
            wantAgentAbilityName = record.second->wantAgentInfo_->abilityName_;
        }
        auto info = std::make_shared<ContinuousTaskInfo>(record.second->abilityName_, record.second->uid_,
            record.second->pid_, record.second->isFromWebview_, record.second->bgModeIds_, record.second->bgSubModeIds_,
            record.second->notificationId_, record.second->continuousTaskId_, record.second->abilityId_,
            wantAgentBundleName, wantAgentAbilityName);
        info->SetBundleName(record.second->bundleName_);
        info->SetAppIndex(record.second->appIndex_);
        info->SetByRequestObject(record.second->isByRequestObject_);
        list.push_back(info);
    }
    return ERR_OK;
}

void BgContinuousTaskMgr::StopContinuousTask(int32_t uid, int32_t subReason, uint32_t taskType, const std::string &key)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    auto self = shared_from_this();
    auto task = [self, uid, subReason, taskType, key]() {
        if (self) {
            self->HandleStopContinuousTask(uid, subReason, taskType, key);
        }
    };
    handler_->PostTask(task);
}

void BgContinuousTaskMgr::HandleStopContinuousTask(int32_t uid, int32_t subReason, uint32_t taskType,
    const std::string &key)
{
    BGTASK_LOGI("taskType: %{public}d, key %{public}s", taskType, key.c_str());
    if (taskType == BackgroundMode::DATA_TRANSFER) {
        RemoveContinuousTaskRecordByUidAndMode(uid, taskType);
        return;
    }
    if (taskType == ALL_MODES) {
        RemoveContinuousTaskRecordByUid(uid);
        return;
    }
    if (continuousTaskInfosMap_.find(key) == continuousTaskInfosMap_.end()) {
        return;
    }
    auto record = continuousTaskInfosMap_.at(key);
    int32_t detailedCancelReason_ = ContinuousTaskCancelReason::INVALID_REASON;
    if (record->bgModeIds_.size() > 0) {
        /* 多类型时，返回第一个类型对应的检测失败原因 */
        detailedCancelReason_ = BackgroundMode::GetDetailedCancelReasonFromMode(record->bgModeIds_[0],
            subReason);
    }
    SetReason(key, FREEZE_CANCEL, detailedCancelReason_);
    StopBackgroundRunningByTask(record);
}

void BgContinuousTaskMgr::SuspendContinuousTask(
    int32_t uid, int32_t subReason, int32_t mode, const std::string &key, bool isStandby)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    auto self = shared_from_this();
    auto task = [self, uid, subReason, mode, key, isStandby]() {
        if (!self) {
            return;
        }
        bool hasCallback = self->IsExistCallback(uid, CONTINUOUS_TASK_SUSPEND);
        if (isStandby) {
            if (hasCallback) {
                self->HandleSuspendContinuousTaskByStandby(uid, subReason, mode, key);
            }
            return;
        }
        if (hasCallback) {
            self->HandleSuspendContinuousTask(uid, subReason, mode, key);
        } else {
            self->HandleStopContinuousTask(uid, subReason, 0, key);
        }
    };
    handler_->PostTask(task);
}

bool BgContinuousTaskMgr::IsExistCallback(int32_t uid, uint32_t type)
{
    for (auto iter = bgTaskSubscribers_.begin(); iter != bgTaskSubscribers_.end(); ++iter) {
        if ((*iter)->isHap_ && (*iter)->uid_ == uid && (((*iter)->flag_ & type) > 0)) {
            BGTASK_LOGD("flag: %{public}u", (*iter)->flag_);
            return true;
        }
    }
    return false;
}

void BgContinuousTaskMgr::HandleSuspendContinuousTask(int32_t uid, int32_t subReason, int32_t mode,
    const std::string &key)
{
    if (continuousTaskInfosMap_.find(key) == continuousTaskInfosMap_.end()) {
        BGTASK_LOGW("suspend TaskInfo failure, no matched task: %{public}s", key.c_str());
        return;
    }
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        if (iter->second->GetUid() != uid || iter->first != key) {
            ++iter;
            continue;
        }
        BGTASK_LOGW("SuspendContinuousTask mode: %{public}d, key %{public}s", mode, key.c_str());
        iter->second->suspendState_ = true;
        iter->second->isStandby_ = false;
        uint32_t reasonValue = ContinuousTaskSuspendReason::GetSuspendReasonValue(mode, false, subReason);
        if (reasonValue == 0) {
            iter->second->suspendReason_ = -1;
        } else {
            iter->second->suspendReason_ = static_cast<int32_t>(reasonValue);
        }
        OnContinuousTaskChanged(iter->second, ContinuousTaskEventTriggerType::TASK_SUSPEND);
        RefreshTaskRecord();
        break;
    }
    // 暂停状态取消长时任务通知
    if (continuousTaskInfosMap_[key] != nullptr) {
        auto record = continuousTaskInfosMap_[key];
        NotificationTools::GetInstance()->CancelNotification(record->GetNotificationLabel(),
            record->GetNotificationId());
        int32_t subNotificationId = record->GetSubNotificationId();
        if (subNotificationId != -1 && record->isByRequestObject_) {
            std::string subNotificationLabel = record->GetSubNotificationLabel();
            NotificationTools::GetInstance()->CancelNotification(subNotificationLabel, subNotificationId);
        }
    }
    // 对SA来说，暂停状态等同于取消
    HandleAppContinuousTaskStop(uid);
}

void BgContinuousTaskMgr::HandleSuspendContinuousTaskByStandby(
    int32_t uid, int32_t pid, int32_t mode, const std::string &key)
{
    auto iter = continuousTaskInfosMap_.find(key);
    if (iter == continuousTaskInfosMap_.end()) {
        BGTASK_LOGW("suspend TaskInfo failure, no matched task: %{public}s", key.c_str());
        return;
    }
    auto& taskInfo = iter->second;
    if (taskInfo->GetUid() != uid || taskInfo->suspendState_ || taskInfo->isStandbySuspend_) {
        BGTASK_LOGW("suspend uid or state fail, task: %{public}s", key.c_str());
        return;
    }
    BGTASK_LOGW("HandleSuspendContinuousTaskByStandby mode: %{public}d, key %{public}s, uid %{public}d",
        mode, key.c_str(), uid);
    taskInfo->isStandby_ = true;
    taskInfo->isStandbySuspend_ = true;
    uint32_t reasonValue = ContinuousTaskSuspendReason::GetSuspendReasonValue(mode, true);
    taskInfo->suspendReason_ = (reasonValue == 0) ? -1 : static_cast<int32_t>(reasonValue);
    OnContinuousTaskChanged(taskInfo, ContinuousTaskEventTriggerType::TASK_SUSPEND);
    RefreshTaskRecord();
}

void BgContinuousTaskMgr::ActiveContinuousTask(int32_t uid, int32_t pid, const std::string &key, bool isStandby)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    auto self = shared_from_this();
    auto task = [self, uid, pid, key, isStandby]() {
        if (!self) {
            return;
        }
        if (isStandby) {
            if (self->IsExistCallback(uid, CONTINUOUS_TASK_ACTIVE)) {
                self->HandleActiveContinuousTaskByStandby(uid, pid, key);
            }
            return;
        }
        self->HandleActiveContinuousTask(uid, pid, key);
    };
    handler_->PostTask(task);
}

void BgContinuousTaskMgr::HandleActiveContinuousTask(int32_t uid, int32_t pid, const std::string &key)
{
    std::string notificationLabel = "default";
    int32_t notificationId = ILLEGAL_NOTIFICATION_ID;
    std::vector<int32_t> notificationOldIds {};
    bool needRefreshRecord = false;
    for (auto &iter : continuousTaskInfosMap_) {
        auto &record = iter.second;
        if (record->GetUid() != uid) {
            continue;
        }
        BGTASK_LOGI("uid:%{public}d pid:%{public}d state:%{public}d_%{public}d", uid, pid, record->suspendState_,
            record->audioDetectFail_);
        if (record->suspendState_) {
            record->audioDetectFail_ = false;
            record->suspendState_ = false;
            record->isStandby_ = false;
            OnContinuousTaskChanged(record, ContinuousTaskEventTriggerType::TASK_ACTIVE);
            RecoveryNotification(record, notificationLabel, notificationId, notificationOldIds);
            needRefreshRecord = true;
        } else if (record->audioDetectFail_) {
            record->audioDetectFail_ = false;
            NotifySubscriberAudioTaskStart(record);
            RecoveryNotification(record, notificationLabel, notificationId, notificationOldIds);
            needRefreshRecord = true;
        }
    }
    if (needRefreshRecord) {
        RefreshTaskRecord();
    }
}

void BgContinuousTaskMgr::HandleActiveContinuousTaskByStandby(int32_t uid, int32_t pid, const std::string &key)
{
    for (auto &iter : continuousTaskInfosMap_) {
        if (iter.second->GetUid() != uid || !iter.second->isStandbySuspend_) {
            BGTASK_LOGW("active uid or standbySuspend fail, task: %{public}s", key.c_str());
            continue;
        }
        BGTASK_LOGI("uid: %{public}d, pid: %{public}d", uid, pid);
        iter.second->isStandby_ = true;
        iter.second->isStandbySuspend_ = false;
        OnContinuousTaskChanged(iter.second, ContinuousTaskEventTriggerType::TASK_ACTIVE);
        RefreshTaskRecord();
    }
}

void BgContinuousTaskMgr::HandleActiveNotification(std::shared_ptr<ContinuousTaskRecord> record)
{
    if (record->suspendState_) {
        return;
    }
    if (record->isByRequestObject_ && record->bgModeIds_.size() > 1 &&
        CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
        SendLiveViewAndOtherNotification(record);
    } else {
        SendContinuousTaskNotification(record);
    }
}

void BgContinuousTaskMgr::RecoveryNotification(std::shared_ptr<ContinuousTaskRecord> &record,
    std::string &notificationLabel, int32_t &notificationId, std::vector<int32_t> &notificationOldIds)
{
    if (record->notificationId_ != -1) {
        if (notificationId == ILLEGAL_NOTIFICATION_ID ||
            !CommonUtils::CheckExistId(notificationOldIds, record->notificationId_)) {
            notificationOldIds.push_back(record->notificationId_);
            HandleActiveNotification(record);
            notificationLabel = record->notificationLabel_;
            notificationId = record->notificationId_;
        } else {
            record->notificationLabel_ = notificationLabel;
            record->notificationId_ = notificationId;
        }
    }
}

void BgContinuousTaskMgr::RemoveContinuousTaskRecordByUid(int32_t uid)
{
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        if (iter->second->GetUid() != uid) {
            ++iter;
            continue;
        }
        BGTASK_LOGW("erase key %{public}s", iter->first.c_str());
        iter->second->reason_ = FREEZE_CANCEL;
        iter->second->detailedCancelReason_ = ContinuousTaskCancelReason::SYSTEM_CANCEL_USE_ILLEGALLY;
        OnContinuousTaskChanged(iter->second, ContinuousTaskEventTriggerType::TASK_CANCEL);
        NotificationTools::GetInstance()->CancelNotification(iter->second->GetNotificationLabel(),
            iter->second->GetNotificationId());
        int32_t subNotificationId = iter->second->GetSubNotificationId();
        if (subNotificationId != -1 && iter->second->isByRequestObject_) {
            std::string subNotificationLabel = iter->second->GetSubNotificationLabel();
            NotificationTools::GetInstance()->CancelNotification(subNotificationLabel, subNotificationId);
        }
        iter = continuousTaskInfosMap_.erase(iter);
        RefreshTaskRecord();
    }
    HandleAppContinuousTaskStop(uid);
}

void BgContinuousTaskMgr::RemoveContinuousTaskRecordByUidAndMode(int32_t uid, uint32_t mode)
{
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        if (iter->second->GetUid() != uid) {
            ++iter;
            continue;
        }
        auto findModeIter = std::find(iter->second->bgModeIds_.begin(), iter->second->bgModeIds_.end(), mode);
        if (findModeIter == iter->second->bgModeIds_.end()) {
            ++iter;
            continue;
        }
        iter->second->reason_ = FREEZE_CANCEL;
        iter->second->detailedCancelReason_ = BackgroundMode::GetDetailedCancelReasonFromMode(mode);
        OnContinuousTaskChanged(iter->second, ContinuousTaskEventTriggerType::TASK_CANCEL);
        NotificationTools::GetInstance()->CancelNotification(iter->second->GetNotificationLabel(),
            iter->second->GetNotificationId());
        int32_t subNotificationId = iter->second->GetSubNotificationId();
        if (subNotificationId != -1 && iter->second->isByRequestObject_) {
            std::string subNotificationLabel = iter->second->GetSubNotificationLabel();
            NotificationTools::GetInstance()->CancelNotification(subNotificationLabel, subNotificationId);
        }
        iter = continuousTaskInfosMap_.erase(iter);
        RefreshTaskRecord();
    }
    HandleAppContinuousTaskStop(uid);
}

ErrCode BgContinuousTaskMgr::AddSubscriber(const std::shared_ptr<SubscriberInfo> subscriberInfo)
{
    if (subscriberInfo == nullptr || subscriberInfo->subscriber_ == nullptr ||
        subscriberInfo->subscriber_->AsObject() == nullptr) {
        BGTASK_LOGE("subscriber is null.");
        return ERR_BGTASK_INVALID_PARAM;
    }
    handler_->PostSyncTask([=]() {
        AddSubscriberInner(subscriberInfo);
    });
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::AddSubscriberInner(const std::shared_ptr<SubscriberInfo> subscriberInfo)
{
    BGTASK_LOGD("BgContinuousTaskMgr enter");
    auto remoteObj = subscriberInfo->subscriber_->AsObject();
    auto findSuscriber = [&remoteObj](const auto& target) {
        return remoteObj == target->subscriber_->AsObject();
    };
    auto subscriberIter = find_if(bgTaskSubscribers_.begin(), bgTaskSubscribers_.end(), findSuscriber);
    if (subscriberIter != bgTaskSubscribers_.end()) {
        BGTASK_LOGW("target subscriber already exist");
        if ((*subscriberIter)->isHap_) {
            (*subscriberIter)->flag_ = (*subscriberIter)->flag_ |= subscriberInfo->flag_;
            BGTASK_LOGW("update subscriber success, current flag: %{public}d", (*subscriberIter)->flag_);
        }
        return ERR_BGTASK_OBJECT_EXISTS;
    }
    bgTaskSubscribers_.emplace_back(subscriberInfo);
    if (!susriberDeathRecipient_) {
        susriberDeathRecipient_ = new (std::nothrow) RemoteDeathRecipient(
            [this](const wptr<IRemoteObject> &remote) { this->OnRemoteSubscriberDied(remote); });
    }
    if (susriberDeathRecipient_) {
        remoteObj->AddDeathRecipient(susriberDeathRecipient_);
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::RemoveSubscriber(const sptr<IBackgroundTaskSubscriber> &subscriber, uint32_t flag)
{
    if (subscriber == nullptr) {
        BGTASK_LOGE("subscriber is null.");
        return ERR_BGTASK_INVALID_PARAM;
    }
    handler_->PostSyncTask([=]() {
        RemoveSubscriberInner(subscriber, flag);
    });
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::RemoveSubscriberInner(const sptr<IBackgroundTaskSubscriber> &subscriber, uint32_t flag)
{
    auto remote = subscriber->AsObject();
    if (remote == nullptr) {
        BGTASK_LOGE("Subscriber' object is null.");
        return ERR_BGTASK_INVALID_PARAM;
    }
    auto findSubscriber = [&remote](const auto &info) {
        return remote == info->subscriber_->AsObject();
    };
    auto subscriberIter = find_if(bgTaskSubscribers_.begin(), bgTaskSubscribers_.end(), findSubscriber);
    if (subscriberIter == bgTaskSubscribers_.end()) {
        BGTASK_LOGE("subscriber to remove is not exists.");
        return ERR_BGTASK_INVALID_PARAM;
    }
    if ((*subscriberIter)->isHap_) {
        (*subscriberIter)->flag_ = (*subscriberIter)->flag_ & ~flag;
        BGTASK_LOGW("remove subscriber success, current flag: %{public}d", (*subscriberIter)->flag_);
        if ((*subscriberIter)->flag_ > 0) {
            BGTASK_LOGD("application uid: %{public}d have callback function.", (*subscriberIter)->uid_);
            return ERR_OK;
        }
    }
    if (susriberDeathRecipient_) {
        remote->RemoveDeathRecipient(susriberDeathRecipient_);
    }
    bgTaskSubscribers_.erase(subscriberIter);
    BGTASK_LOGI("Remove continuous task subscriber succeed");
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::HasContinuousTaskByUid(int32_t uid, bool &hasTask)
{
    hasTask = false;
    if (uid <= 0) {
        BGTASK_LOGE("invalid uid: %{public}d", uid);
        return ERR_BGTASK_INVALID_PARAM;
    }

    auto checkTask = [this, uid, &hasTask]() {
        for (const auto &task : continuousTaskInfosMap_) {
            if (task.second != nullptr && task.second->uid_ == uid) {
                hasTask = true;
                return;
            }
        }
    };
    if (handler_ == nullptr) {
        checkTask();
        return ERR_OK;
    }
    handler_->PostSyncTask(checkTask, AppExecFwk::EventQueue::Priority::HIGH);
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::GetContinuousTaskApps(std::vector<std::shared_ptr<ContinuousTaskCallbackInfo>> &list,
    int32_t uid)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }

    ErrCode result = ERR_OK;

    handler_->PostSyncTask([this, &list, uid, &result]() {
        result = this->GetContinuousTaskAppsInner(list, uid);
        }, AppExecFwk::EventQueue::Priority::HIGH);

    return result;
}

ErrCode BgContinuousTaskMgr::GetContinuousTaskAppsInner(std::vector<std::shared_ptr<ContinuousTaskCallbackInfo>> &list,
    int32_t uid, bool includeSuspended)
{
    if (continuousTaskInfosMap_.empty()) {
        return ERR_OK;
    }

    for (auto record : continuousTaskInfosMap_) {
        if (uid != -1 && uid != record.second->uid_) {
            continue;
        }
        if (record.second->suspendState_ && !includeSuspended) {
            continue;
        }
        auto appInfo = std::make_shared<ContinuousTaskCallbackInfo>(record.second->bgModeId_, record.second->uid_,
            record.second->pid_, record.second->abilityName_, record.second->isFromWebview_, record.second->isBatchApi_,
            record.second->bgModeIds_, record.second->abilityId_, record.second->fullTokenId_);
        appInfo->SetContinuousTaskId(record.second->continuousTaskId_);
        appInfo->SetByRequestObject(record.second->isByRequestObject_);
        appInfo->SetSuspendState(record.second->suspendState_);
        appInfo->SetSuspendReason(record.second->suspendReason_);
        list.push_back(appInfo);
    }
    return ERR_OK;
}

std::string BgContinuousTaskMgr::GetAudioNotifyTaskName(int32_t uid)
{
    return "AudioNotifyTask_" + std::to_string(uid);
}

ErrCode BgContinuousTaskMgr::AVSessionNotifyUpdateNotification(int32_t uid, int32_t pid, bool isPublish)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }

    int32_t callingUid = IPCSkeleton::GetCallingUid();
    if (callingUid != AVSESSION_SA_UID) {
        BGTASK_LOGE("continuous task param uid %{public}d is invalid", callingUid);
        return ERR_BGTASK_CHECK_TASK_PARAM;
    }

    ErrCode result = ERR_OK;
    if (isPublish) {
        handler_->PostSyncTask([this, uid, pid, isPublish, &result]() {
            result = this->AVSessionNotifyUpdateNotificationInner(uid, pid, isPublish);
            }, AppExecFwk::EventQueue::Priority::HIGH);
    } else {
        auto task = [weak = weak_from_this(), uid, pid, isPublish]() {
            auto self = weak.lock();
            if (self) {
                self->AVSessionNotifyUpdateNotificationInner(uid, pid, isPublish);
            }
        };
        handler_->PostTask(task, GetAudioNotifyTaskName(uid), NOTIFY_AUDIO_PLAYBACK_DELAY_TIME);
        std::lock_guard<std::mutex> lock(delayTasksMutex_);
        delayTasks_.insert(uid);
    }
    HandleReportAdjustEvent(uid);
    return result;
}

ErrCode BgContinuousTaskMgr::CheckAvsessionSendNotification(int32_t uid, bool isPublish)
{
    auto findAudioDetectFail = [uid](const auto &target) {
        return uid == target.second->GetUid() && target.second->audioDetectFail_;
    };
    auto findAudioDetectFailIter = find_if(continuousTaskInfosMap_.begin(), continuousTaskInfosMap_.end(),
        findAudioDetectFail);
    if (findAudioDetectFailIter == continuousTaskInfosMap_.end()) {
        RemoveAudioPlaybackDelayTask(uid);
        return ERR_OK;
    }
    bool refreshNotification = false;
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        if (iter->second == nullptr || iter->second->GetUid() != uid) {
            iter++;
            continue;
        }
        auto record = iter->second;
        if (!isPublish && CheckPublishTaskNotification(record)) {
            ErrCode ret = SendContinuousTaskNotification(record);
            if (ret ==ERR_OK) {
                refreshNotification = true;
            } else {
                return ret;
            }
        }
        iter++;
    }
    if (refreshNotification) {
        RefreshTaskRecord();
        RemoveAudioPlaybackDelayTask(uid);
    }
    return ERR_OK;
}

void BgContinuousTaskMgr::ReportAvSessionNotificationState(int32_t uid, bool isPublish)
{
#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
    auto reportedIter = reportedAvSessionNotification_.find(uid);
    bool lastReported = (reportedIter != reportedAvSessionNotification_.end()) ? reportedIter->second : false;
    if (lastReported != isPublish) {
        TaskNotificationSubscriber::ReportCapsuleNotificationState(uid, isPublish);
        reportedAvSessionNotification_[uid] = isPublish;
    }
#endif
}

ErrCode BgContinuousTaskMgr::RefreshNotificationByAvSession(int32_t uid)
{
    ErrCode result = ERR_OK;
    bool refershContinuousTask = false;
    std::map<std::string, std::pair<std::string, std::string>> newPromptInfos;
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        if (iter->second == nullptr || iter->second->GetUid() != uid ||
            CommonUtils::CheckExistMode(iter->second->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
            iter++;
            continue;
        }
        auto record = iter->second;
        refershContinuousTask = true;
        std::string mainAbilityLabel = GetMainAbilityLabel(record->bundleName_, record->userId_);
        std::string notificationText = GetNotificationText(record);
        if (notificationText.empty()) {
            result = NotificationTools::GetInstance()->CancelNotification(
                record->GetNotificationLabel(), record->GetNotificationId());
            record->notificationId_ = -1;
        } else {
            newPromptInfos.emplace(record->notificationLabel_, std::make_pair(mainAbilityLabel, notificationText));
            NotificationTools::GetInstance()->RefreshContinuousNotifications(newPromptInfos, bgTaskUid_);
        }
        iter++;
    }
    if (refershContinuousTask) {
        RefreshTaskRecord();
    }
    return result;
}

ErrCode BgContinuousTaskMgr::AVSessionNotifyUpdateNotificationInner(int32_t uid, int32_t pid, bool isPublish)
{
    BGTASK_LOGI("uid: %{public}d, isPublish: %{public}d", uid, isPublish);
    avSessionNotification_[uid] = isPublish;
    if (isPublish) {
        RemoveAudioPlaybackDelayTask(uid);
    }
    auto findUid = [uid](const auto &target) {
        return uid == target.second->GetUid();
    };
    auto findUidIter = find_if(continuousTaskInfosMap_.begin(), continuousTaskInfosMap_.end(), findUid);
    if (findUidIter == continuousTaskInfosMap_.end()) {
        RemoveAudioPlaybackDelayTask(uid);
#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
        // clear the reported state so that a reused uid can report the next notification again
        reportedAvSessionNotification_.erase(uid);
#endif
        return ERR_BGTASK_OBJECT_NOT_EXIST;
    }

    ReportAvSessionNotificationState(uid, isPublish);
    ErrCode result = CheckAvsessionSendNotification(uid, isPublish);
    if (result != ERR_OK) {
        return result;
    }
    result = RefreshNotificationByAvSession(uid);
    RemoveAudioPlaybackDelayTask(uid);
    return result;
}

bool BgContinuousTaskMgr::CheckPublishTaskNotification(const std::shared_ptr<ContinuousTaskRecord> record)
{
    // 发送播音类型任务通知
    bool sendAudioNofication = record->bgModeIds_.size() == 1 &&
        record->bgModeIds_[0] == BackgroundMode::AUDIO_PLAYBACK;
    // 发送包含USB类型任务通知
    bool sendUsbNotification = CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::USB_CONNECTION) &&
        record->notificationId_ == -1;
    return sendAudioNofication || sendUsbNotification;
}

void BgContinuousTaskMgr::RemoveAudioPlaybackDelayTask(int32_t uid)
{
    std::lock_guard<std::mutex> lock(delayTasksMutex_);
    auto delayTaskIter = delayTasks_.find(uid);
    if (delayTaskIter == delayTasks_.end()) {
        return;
    }
    handler_->RemoveTask(GetAudioNotifyTaskName(uid));
    delayTasks_.erase(delayTaskIter);
}

void BgContinuousTaskMgr::SuspendContinuousAudioTask(int32_t uid)
{
    if (!isSysReady_.load()) {
        return;
    }
    auto self = shared_from_this();
    auto task = [self, uid]() {
        if (self) {
            self->HandleSuspendContinuousAudioTask(uid);
        }
    };
    handler_->PostTask(task);
}

std::shared_ptr<ContinuousTaskCallbackInfo> BgContinuousTaskMgr::MakeCallbackInfo(
    const std::shared_ptr<ContinuousTaskRecord> record)
{
    if (record == nullptr) {
        return nullptr;
    }
    auto callback = std::make_shared<ContinuousTaskCallbackInfo>(record->GetBgModeId(), record->GetUid(),
        record->GetPid(), record->GetAbilityName(), record->IsFromWebview(), record->isBatchApi_, record->bgModeIds_,
        record->abilityId_, record->fullTokenId_);
    callback->SetContinuousTaskId(record->continuousTaskId_);
    callback->SetCancelReason(record->reason_);
    callback->SetDetailedCancelReason(record->detailedCancelReason_);
    callback->SetSuspendState(record->suspendState_);
    callback->SetSuspendReason(record->suspendReason_);
    callback->SetByRequestObject(record->isByRequestObject_);
    callback->SetBundleName(record->bundleName_);
    callback->SetUserId(record->userId_);
    callback->SetAppIndex(record->appIndex_);
    callback->SetNotificationId(record->notificationId_);
    callback->SetBackgroundSubModes(record->bgSubModeIds_);
    if (record->wantAgentInfo_ != nullptr) {
        callback->SetWantAgentBundleName(record->wantAgentInfo_->bundleName_);
        callback->SetWantAgentAbilityName(record->wantAgentInfo_->abilityName_);
    }
    callback->SetStandby(record->isStandby_);
    callback->SetFromComponent(record->isFromComponent_);
    callback->SetRenderPids(record->renderPids_);
    return callback;
}

void BgContinuousTaskMgr::NotifySubscriberAudioTaskStop(const std::shared_ptr<ContinuousTaskRecord> continuousTaskInfo)
{
    if (bgTaskSubscribers_.empty()) {
        return;
    }
    auto continuousTaskCallbackInfo = MakeCallbackInfo(continuousTaskInfo);
    if (continuousTaskCallbackInfo == nullptr) {
        return;
    }
    const ContinuousTaskCallbackInfo& taskCallbackInfoRef = *continuousTaskCallbackInfo;
    for (auto iter = bgTaskSubscribers_.begin(); iter != bgTaskSubscribers_.end(); ++iter) {
        if ((*iter)->isHap_ && (*iter)->subscriber_) {
            if (((*iter)->flag_ & SUBSCRIBER_BACKGROUND_TASK_STATE) > 0) {
                (*iter)->subscriber_->OnContinuousTaskStop(taskCallbackInfoRef);
            }
        }
    }
}

void BgContinuousTaskMgr::NotifySubscriberAudioTaskStart(const std::shared_ptr<ContinuousTaskRecord> continuousTaskInfo)
{
    if (bgTaskSubscribers_.empty()) {
        return;
    }
    auto continuousTaskCallbackInfo = MakeCallbackInfo(continuousTaskInfo);
    if (continuousTaskCallbackInfo == nullptr) {
        return;
    }
    const ContinuousTaskCallbackInfo& taskCallbackInfoRef = *continuousTaskCallbackInfo;
    for (auto iter = bgTaskSubscribers_.begin(); iter != bgTaskSubscribers_.end(); ++iter) {
        if ((*iter)->isHap_ && (*iter)->subscriber_) {
            if (((*iter)->flag_ & SUBSCRIBER_BACKGROUND_TASK_STATE) > 0) {
                (*iter)->subscriber_->OnContinuousTaskStart(taskCallbackInfoRef);
            }
        }
    }
}

void BgContinuousTaskMgr::HandleSuspendContinuousAudioTask(int32_t uid)
{
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        if (iter->second->GetUid() == uid &&
            CommonUtils::CheckExistMode(iter->second->bgModeIds_, BackgroundMode::AUDIO_PLAYBACK)) {
            iter->second->audioDetectFail_ = true;
            NotificationTools::GetInstance()->CancelNotification(iter->second->GetNotificationLabel(),
                iter->second->GetNotificationId());
            if (!IsExistCallback(uid, CONTINUOUS_TASK_SUSPEND)) {
                NotifySubscriberAudioTaskStop(iter->second);
                iter++;
                continue;
            }
            if (iter->second->GetSuspendAudioTaskTimes() == 0) {
                iter->second->suspendState_ = true;
                iter->second->suspendAudioTaskTimes_ = 1;
                iter->second->suspendReason_ =
                    static_cast<int32_t>(ContinuousTaskSuspendReason::SYSTEM_SUSPEND_AUDIO_PLAYBACK_NOT_RUNNING);
                OnContinuousTaskChanged(iter->second, ContinuousTaskEventTriggerType::TASK_SUSPEND);
                RefreshTaskRecord();
                iter++;
            } else {
                iter->second->reason_ = FREEZE_CANCEL;
                iter->second->detailedCancelReason_ =
                    static_cast<int32_t>(ContinuousTaskCancelReason::SYSTEM_CANCEL_AUDIO_PLAYBACK_NOT_RUNNING);
                OnContinuousTaskChanged(iter->second, ContinuousTaskEventTriggerType::TASK_CANCEL);
                iter = continuousTaskInfosMap_.erase(iter);
                RefreshTaskRecord();
            }
        } else {
            iter++;
        }
    }
    HandleAppContinuousTaskStop(uid);
}

ErrCode BgContinuousTaskMgr::ShellDump(const std::vector<std::string> &dumpOption, std::vector<std::string> &dumpInfo)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    ErrCode result = ERR_OK;
    handler_->PostSyncTask([&]() {
        result = ShellDumpInner(dumpOption, dumpInfo);
    });

    return result;
}

ErrCode BgContinuousTaskMgr::ShellDumpInner(const std::vector<std::string> &dumpOption,
    std::vector<std::string> &dumpInfo)
{
    if (dumpOption.size() <= 1) {
        BGTASK_LOGW("Invalid dump param number, need at least 2 params.");
        return ERR_INVALID_VALUE;
    }
    if (dumpOption[1] == DUMP_PARAM_LIST_ALL) {
        DumpAllTaskInfo(dumpInfo);
    } else if (dumpOption[1] == DUMP_PARAM_CANCEL_ALL) {
        DumpCancelTask(dumpOption, true);
    } else if (dumpOption[1] == DUMP_PARAM_CANCEL) {
        DumpCancelTask(dumpOption, false);
    } else if (dumpOption[1] == DUMP_PARAM_GET) {
        BgContinuousTaskDumper::GetInstance()->DumpGetTask(dumpOption, dumpInfo);
    } else if (dumpOption[1] == DUMP_INNER_TASK) {
        BgContinuousTaskDumper::GetInstance()->DebugContinuousTask(dumpOption, dumpInfo);
    } else {
        BGTASK_LOGW("invalid dump param");
    }
    return ERR_OK;
}

void BgContinuousTaskMgr::DumpAllTaskInfo(std::vector<std::string> &dumpInfo)
{
    std::stringstream stream;
    if (continuousTaskInfosMap_.empty()) {
        dumpInfo.emplace_back("No running continuous task\n");
        return;
    }
    std::unordered_map<std::string, std::shared_ptr<ContinuousTaskRecord>>::iterator iter;
    uint32_t index = 1;
    for (iter = continuousTaskInfosMap_.begin(); iter != continuousTaskInfosMap_.end(); ++iter) {
        stream.str("");
        stream.clear();
        stream << "No." << index;
        stream << "\tcontinuousTaskKey: " << iter->first << "\n";
        stream << "\tcontinuousTaskValue:" << "\n";
        stream << "\t\tbundleName: " << iter->second->GetBundleName() << "\n";
        stream << "\t\tabilityName: " << iter->second->GetAbilityName() << "\n";
        stream << "\t\tsuspendState: " << (iter->second->suspendState_ ? "true" : "false") << "\n";
        stream << "\t\tisFromWebview: " << (iter->second->IsFromWebview() ? "true" : "false") << "\n";
        stream << "\t\tisFromNewApi: " << (iter->second->IsNewApi() ? "true" : "false") << "\n";
        stream << "\t\tbackgroundMode: " << BackgroundMode::GetBackgroundModeStr(
            iter->second->GetBgModeId()) << "\n";
        stream << "\t\tisBatchApi: " << (iter->second->isBatchApi_ ? "true" : "false") << "\n";
        stream << "\t\tbackgroundModes: " << iter->second->ToString(iter->second->bgModeIds_) << "\n";
        stream << "\t\tbackgroundSubModes: " << iter->second->ToString(iter->second->bgSubModeIds_) << "\n";
        stream << "\t\tuid: " << iter->second->GetUid() << "\n";
        stream << "\t\tuserId: " << iter->second->GetUserId() << "\n";
        stream << "\t\tpid: " << iter->second->GetPid() << "\n";
        stream << "\t\tnotificationLabel: " << iter->second->GetNotificationLabel() << "\n";
        stream << "\t\tnotificationId: " << iter->second->GetNotificationId() << "\n";
        if (iter->second->GetSubNotificationId() != -1 && iter->second->isByRequestObject_) {
            stream << "\t\tsubNotificationLabel: " << iter->second->GetSubNotificationLabel() << "\n";
            stream << "\t\tsubNotificationId: " << iter->second->GetSubNotificationId() << "\n";
        }
        stream << "\t\tcontinuousTaskId: " << iter->second->continuousTaskId_ << "\n";
        if (iter->second->wantAgentInfo_ != nullptr) {
            stream << "\t\twantAgentBundleName: " << iter->second->wantAgentInfo_->bundleName_ << "\n";
            stream << "\t\twantAgentAbilityName: " << iter->second->wantAgentInfo_->abilityName_ << "\n";
        } else {
            stream << "\t\twantAgentBundleName: " << "NULL" << "\n";
            stream << "\t\twantAgentAbilityName: " << "NULL" << "\n";
        }
        stream << "\t\tisCombinedTaskNotification: " <<
            (iter->second->isCombinedTaskNotification_ ? "true" : "false") << "\n";
        stream << "\t\tcombinedNotificationTaskId: " << iter->second->combinedNotificationTaskId_ << "\n";
        stream << "\t\tisByRequestObject: " << (iter->second->isByRequestObject_ ? "true" : "false") << "\n";
        stream << "\n";
        dumpInfo.emplace_back(stream.str());
        index++;
    }
}

void BgContinuousTaskMgr::DumpCancelTask(const std::vector<std::string> &dumpOption, bool cleanAll)
{
    if (cleanAll) {
        std::set<int32_t> uids;
        for (auto item : continuousTaskInfosMap_) {
            NotificationTools::GetInstance()->CancelNotification(item.second->GetNotificationLabel(),
                item.second->GetNotificationId());
            OnContinuousTaskChanged(item.second, ContinuousTaskEventTriggerType::TASK_CANCEL);
            uids.insert(item.second->uid_);
        }
        continuousTaskInfosMap_.clear();
        RefreshTaskRecord();
        for (int32_t uid : uids) {
            HandleAppContinuousTaskStop(uid);
        }
    } else {
        if (dumpOption.size() < MAX_DUMP_PARAM_NUMS) {
            return;
        }
        std::string taskKey = dumpOption[2];
        auto iter = continuousTaskInfosMap_.find(taskKey);
        if (iter == continuousTaskInfosMap_.end()) {
            return;
        }
        StopBackgroundRunningByTask(iter->second);
    }
}

void BgContinuousTaskMgr::SetReason(const std::string &mapKey, int32_t reason, int32_t detailedCancelReason)
{
    auto iter = continuousTaskInfosMap_.find(mapKey);
    if (iter == continuousTaskInfosMap_.end()) {
        BGTASK_LOGW("SetReason failure, no matched task: %{public}s", mapKey.c_str());
        return;
    }
    auto record = iter->second;
    record->reason_ = reason;
    if (detailedCancelReason != ContinuousTaskCancelReason::INVALID_REASON) {
        record->detailedCancelReason_ = detailedCancelReason;
        BGTASK_LOGI("detailedCancelReason: %{public}d", detailedCancelReason);
    }
}

bool BgContinuousTaskMgr::StopContinuousTaskByUser(
    const std::string &mapKey, bool isSubNotification, int32_t deleteReason)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return false;
    }
    int32_t detailedCancelReason = ContinuousTaskCancelReason::USER_CANCEL_REMOVE_NOTIFICATION;
#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
    if (deleteReason >= Notification::NotificationConstant::TRIGGER_EIGHT_HOUR_REASON_DELETE &&
        deleteReason <= Notification::NotificationConstant::TRIGGER_THIRTY_MINUTES_REASON_DELETE) {
        detailedCancelReason = ContinuousTaskCancelReason::SYSTEM_CANCEL_DATA_TRANSFER_NOT_UPDATE;
    }
#endif
    bool result = true;
    handler_->PostSyncTask([this, mapKey, isSubNotification, &result, detailedCancelReason]() {
        SetReason(mapKey, REMOVE_NOTIFICATION_CANCEL, detailedCancelReason);
        result = StopContinuousTaskByUserInner(mapKey, isSubNotification);
    });
    return result;
}

bool BgContinuousTaskMgr::StopContinuousTaskByUserInner(const std::string &key, bool isSubNotification)
{
    auto removeTask = continuousTaskInfosMap_.find(key);
    if (removeTask == continuousTaskInfosMap_.end()) {
        BGTASK_LOGE("can not find key: %{public}s", key.c_str());
        return false;
    }
    int32_t notificationId = removeTask->second->GetNotificationId();
    if (notificationId != -1) {
        std::string notificationLabel = removeTask->second->GetNotificationLabel();
        auto iter = continuousTaskInfosMap_.begin();
        while (iter != continuousTaskInfosMap_.end()) {
            if (iter->second->notificationId_ != notificationId ||
                iter->second->notificationLabel_ != notificationLabel) {
                ++iter;
                continue;
            }
            auto record = iter->second;
            record->reason_ = REMOVE_NOTIFICATION_CANCEL;
            OnContinuousTaskChanged(record, ContinuousTaskEventTriggerType::TASK_CANCEL);
            BGTASK_LOGE("remove task key: %{public}s, because notification remove", iter->first.c_str());
            if (isSubNotification) {
                NotificationTools::GetInstance()->CancelNotification(
                    record->notificationLabel_, record->notificationId_);
            } else if (record->subNotificationId_ != -1 && record->isByRequestObject_) {
                NotificationTools::GetInstance()->CancelNotification(
                    record->subNotificationLabel_, record->subNotificationId_);
            }
            iter = continuousTaskInfosMap_.erase(iter);
            HandleAppContinuousTaskStop(record->uid_);
            RefreshTaskRecord();
        }
    }
    return true;
}

bool BgContinuousTaskMgr::StopBannerContinuousTaskByUser(const std::string &label)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return false;
    }
    bool result = true;
    handler_->PostSyncTask([this, label, &result]() {
        result = StopBannerContinuousTaskByUserInner(label);
    });
    return result;
}

bool BgContinuousTaskMgr::StopBannerContinuousTaskByUserInner(const std::string &label)
{
    auto iter = bannerNotificationRecord_.find(label);
    if (iter != bannerNotificationRecord_.end()) {
        auto record = iter->second;
        // 本次授权记录没有被用户授权，则清除记录
        if (record->GetAuthResult() != UserAuthResult::GRANTED_ONCE &&
            record->GetAuthResult() != UserAuthResult::GRANTED_ALWAYS) {
            bannerNotificationRecord_.erase(label);
            RefreshAuthRecord();
        } else {
            BGTASK_LOGI("authorization has been granted, label key: %{public}s", label.c_str());
        }
    }
    return true;
}

void BgContinuousTaskMgr::OnRemoteSubscriberDied(const wptr<IRemoteObject> &object)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    if (object == nullptr) {
        BGTASK_LOGE("remote object is null.");
        return;
    }
    handler_->PostSyncTask([this, &object]() { this->OnRemoteSubscriberDiedInner(object); });
}

void BgContinuousTaskMgr::OnRemoteSubscriberDiedInner(const wptr<IRemoteObject> &object)
{
    sptr<IRemoteObject> objectProxy = object.promote();
    if (!objectProxy) {
        BGTASK_LOGE("get remote object failed");
        return;
    }
    auto iter = bgTaskSubscribers_.begin();
    while (iter != bgTaskSubscribers_.end()) {
        if ((*iter)->subscriber_->AsObject() == objectProxy) {
            BGTASK_LOGI("subscriber:%{public}d died", (*iter)->pid_);
            iter = bgTaskSubscribers_.erase(iter);
        } else {
            iter++;
        }
    }
    BGTASK_LOGI("continuous subscriber die, list size is %{public}d", static_cast<int>(bgTaskSubscribers_.size()));
}

void BgContinuousTaskMgr::OnAbilityStateChanged(int32_t uid, const std::string &abilityName, int32_t abilityId)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    if (abilityName.empty()) {
        BGTASK_LOGE("abilityName is empty!");
        return;
    }
    StopBackgroundRunningByContext(uid, abilityName, abilityId);
}

void BgContinuousTaskMgr::OnAppStopped(int32_t uid)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        if (iter->second->uid_ == uid) {
            auto record = iter->second;
            BGTASK_LOGI("uid: %{public}d, bundleName: %{public}s abilityName: %{public}s"
                "bgModeId: %{public}d, abilityId: %{public}d", uid, record->bundleName_.c_str(),
                record->abilityName_.c_str(), record->bgModeId_, record->abilityId_);
            record->reason_ = SYSTEM_CANCEL;
            OnContinuousTaskChanged(record, ContinuousTaskEventTriggerType::TASK_CANCEL);
            if (record->GetNotificationId() != -1) {
                NotificationTools::GetInstance()->CancelNotification(
                    record->GetNotificationLabel(), record->GetNotificationId());
            }
            if (record->subNotificationId_ != -1 && record->isByRequestObject_) {
                NotificationTools::GetInstance()->CancelNotification(
                    record->subNotificationLabel_, record->subNotificationId_);
            }
            iter = continuousTaskInfosMap_.erase(iter);
            HandleAppContinuousTaskStop(record->uid_);
            RefreshTaskRecord();
        } else {
            iter++;
        }
    }
    std::string stopBundleName;
    int32_t stopAppIndex;
    if (!BundleManagerHelper::GetInstance()->GetAppIndexAndBundleNameByUid(uid, stopAppIndex, stopBundleName)) {
        BGTASK_LOGW("get bundleName and appIndex failed, uid: %{public}d", uid);
        return;
    }
    auto iterAuth = bannerNotificationRecord_.begin();
    while (iterAuth != bannerNotificationRecord_.end()) {
        auto bannerRecord = iterAuth->second;
        if (bannerRecord->GetBundleName() == stopBundleName && bannerRecord->GetAppIndex() == stopAppIndex &&
            bannerRecord->GetAuthResult() == static_cast<int32_t>(UserAuthResult::GRANTED_ONCE)) {
            BGTASK_LOGI("uid: %{public}d app stop, remove allow once time auth record.", uid);
            iterAuth = bannerNotificationRecord_.erase(iterAuth);
            RefreshAuthRecord();
        } else {
            iterAuth++;
        }
    }
}

void BgContinuousTaskMgr::OnBackSendAvsessionNotification(int32_t uid)
{
    for (const auto &task : continuousTaskInfosMap_) {
        auto record = task.second;
        if (record == nullptr || record->GetUid() != uid || record->GetNotificationId() != -1) {
            continue;
        }
        auto iter = avSessionNotification_.find(uid);
        bool isPublish = (iter != avSessionNotification_.end()) ? iter->second : false;
        if (!isPublish && record->isByRequestObject_ && record->bgModeIds_.size() == 1 &&
            CommonUtils::CheckExistMode(record->bgSubModeIds_,
            BackgroundTaskSubmode::SUBMODE_AVSESSION_AUDIO_PLAYBACK)) {
            SendAvsessionNotification(record);
        }
    }
}

void BgContinuousTaskMgr::OnAppStateChanged(int32_t uid, int32_t state, int32_t preloadMode)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    if (state == static_cast<int32_t>(AppExecFwk::ApplicationState::APP_STATE_FOREGROUND)) {
        appOnForeground_.insert(uid);
#ifdef GAME_PRE_LAUNCH_ENABLE
        // preloadMode != GAME_PRELAUNCH, 游戏预启动结束
        if (preloadMode != static_cast<int32_t>(AppExecFwk::PreloadMode::GAME_PRELAUNCH) &&
            DelayedSingleton<GamePreLaunchMgr>::GetInstance()->IsGamePreLaunchApp(uid)) {
            BGTASK_LOGI("uid: %{public}d the game pre-launch is complete", uid);
            DelayedSingleton<GamePreLaunchMgr>::GetInstance()->RemoveGamePreLaunchApp(uid);
        }
#endif
        return;
    }

    appOnForeground_.erase(uid);
    applyTaskOnForeground_.erase(uid);
    if (continuousTaskInfosMap_.empty()) {
        BGTASK_LOGD("continuousTaskInfosMap is empty");
        return;
    }
    std::vector<uint32_t> appliedModeIds {};
    for (const auto &task : continuousTaskInfosMap_) {
        if (!task.second || task.second->GetUid() != uid) {
            continue;
        }
        std::vector<uint32_t> bgModeIds = task.second->bgModeIds_;
        for (const auto &mode : bgModeIds) {
            if (!std::count(appliedModeIds.begin(), appliedModeIds.end(), mode)) {
                appliedModeIds.push_back(mode);
            }
        }
    }
    applyTaskOnForeground_.emplace(uid, appliedModeIds);
    std::string modeStr = CommonUtils::ModesToString(appliedModeIds);
    BGTASK_LOGD("uid: %{public}d to background, continuous modes: %{public}s", uid, modeStr.c_str());
    OnBackSendAvsessionNotification(uid);
}

uint32_t BgContinuousTaskMgr::GetModeNumByTypeIds(const std::vector<uint32_t> &typeIds)
{
    uint32_t modeNum = 0;
    for (auto mode : typeIds) {
        modeNum |= (1 << (mode - 1));
    }
    return modeNum;
}

bool BgContinuousTaskMgr::CanNotifyHap(const std::shared_ptr<SubscriberInfo> subscriberInfo,
    const std::shared_ptr<ContinuousTaskCallbackInfo> &callbackInfo)
{
    if (subscriberInfo->isHap_ && subscriberInfo->uid_ == callbackInfo->GetCreatorUid()) {
        if (callbackInfo->GetCancelReason() == REMOVE_NOTIFICATION_CANCEL && callbackInfo->IsFromComponent()) {
            return false;
        }
        if (callbackInfo->GetCancelReason() == REMOVE_NOTIFICATION_CANCEL ||
            callbackInfo->GetCancelReason() == FREEZE_CANCEL) {
            return true;
        }
    }
    return false;
}

void BgContinuousTaskMgr::NotifySubscribers(ContinuousTaskEventTriggerType changeEventType,
    const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo)
{
    if (continuousTaskCallbackInfo == nullptr) {
        BGTASK_LOGD("continuousTaskCallbackInfo is null");
        return;
    }
    switch (changeEventType) {
        case ContinuousTaskEventTriggerType::TASK_START:
            NotifySubscribersTaskStart(continuousTaskCallbackInfo);
            break;
        case ContinuousTaskEventTriggerType::TASK_UPDATE:
            NotifySubscribersTaskUpdate(continuousTaskCallbackInfo);
            break;
        case ContinuousTaskEventTriggerType::TASK_CANCEL:
            NotifySubscribersTaskCancel(continuousTaskCallbackInfo);
            break;
        case ContinuousTaskEventTriggerType::TASK_SUSPEND:
            NotifySubscribersTaskSuspend(continuousTaskCallbackInfo);
            break;
        case ContinuousTaskEventTriggerType::TASK_ACTIVE:
            NotifySubscribersTaskActive(continuousTaskCallbackInfo);
            break;
        default:
            BGTASK_LOGE("unknow ContinuousTaskEventTriggerType: %{public}d", changeEventType);
            break;
    }
}

void BgContinuousTaskMgr::NotifySubscribersTaskStart(
    const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo)
{
    BackgroundTaskObserver::GetInstance().OnContinuousTaskStart(continuousTaskCallbackInfo);
    const ContinuousTaskCallbackInfo& taskCallbackInfoRef = *continuousTaskCallbackInfo;
    for (auto iter = bgTaskSubscribers_.begin(); iter != bgTaskSubscribers_.end(); ++iter) {
        BGTASK_LOGD("continuous task start callback trigger");
        if (!(*iter)->isHap_ && (*iter)->subscriber_) {
            (*iter)->subscriber_->OnContinuousTaskStart(taskCallbackInfoRef);
        } else if ((*iter)->isHap_ && (*iter)->subscriber_) {
            if (((*iter)->flag_ & SUBSCRIBER_BACKGROUND_TASK_STATE) > 0) {
                (*iter)->subscriber_->OnContinuousTaskStart(taskCallbackInfoRef);
            }
        }
    }
}

void BgContinuousTaskMgr::NotifySubscribersTaskUpdate(
    const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo)
{
    BackgroundTaskObserver::GetInstance().OnContinuousTaskUpdate(continuousTaskCallbackInfo);
    const ContinuousTaskCallbackInfo& taskCallbackInfoRef = *continuousTaskCallbackInfo;
    for (auto iter = bgTaskSubscribers_.begin(); iter != bgTaskSubscribers_.end(); ++iter) {
        BGTASK_LOGD("continuous task update callback trigger");
        if (!(*iter)->isHap_ && (*iter)->subscriber_) {
            (*iter)->subscriber_->OnContinuousTaskUpdate(taskCallbackInfoRef);
        } else if ((*iter)->isHap_ && (*iter)->subscriber_) {
            if (((*iter)->flag_ & SUBSCRIBER_BACKGROUND_TASK_STATE) > 0) {
                (*iter)->subscriber_->OnContinuousTaskUpdate(taskCallbackInfoRef);
            }
        }
    }
}

void BgContinuousTaskMgr::NotifySubscribersTaskCancel(
    const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo)
{
    BackgroundTaskObserver::GetInstance().OnContinuousTaskStop(continuousTaskCallbackInfo);
    ContinuousTaskCallbackInfo& taskCallbackInfoRef = *continuousTaskCallbackInfo;
    for (auto iter = bgTaskSubscribers_.begin(); iter != bgTaskSubscribers_.end(); ++iter) {
        BGTASK_LOGD("continuous task stop callback trigger");
        if (!(*iter)->isHap_ && (*iter)->subscriber_) {
            // notify all sa
            (*iter)->subscriber_->OnContinuousTaskStop(taskCallbackInfoRef);
        } else if ((*iter)->isHap_ && (*iter)->subscriber_) {
            if (CanNotifyHap(*iter, continuousTaskCallbackInfo) ||
                (((*iter)->flag_ & SUBSCRIBER_BACKGROUND_TASK_STATE) > 0)) {
                (*iter)->subscriber_->OnContinuousTaskStop(taskCallbackInfoRef);
            }
        }
    }
}

void BgContinuousTaskMgr::NotifySubscribersTaskSuspend(
    const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo)
{
    const bool isNotStandby = !continuousTaskCallbackInfo->IsStandby();
    if (isNotStandby) {
        BackgroundTaskObserver::GetInstance().OnContinuousTaskStop(continuousTaskCallbackInfo);
    }
    const ContinuousTaskCallbackInfo& taskCallbackInfoRef = *continuousTaskCallbackInfo;
    for (auto iter = bgTaskSubscribers_.begin(); iter != bgTaskSubscribers_.end(); ++iter) {
        if (!(*iter)->isHap_ && (*iter)->subscriber_ && isNotStandby) {
            // 对SA来说，长时任务暂停状态等同于取消长时任务，保持原有逻辑；功耗检测失败不回调SA
            BGTASK_LOGD("continuous task suspend callback trigger");
            (*iter)->subscriber_->OnContinuousTaskStop(taskCallbackInfoRef);
        } else if ((*iter)->isHap_ && (*iter)->subscriber_) {
            // 回调所有注册的subscriber
            if ((((*iter)->flag_ & SUBSCRIBER_BACKGROUND_TASK_STATE) > 0) && isNotStandby) {
                (*iter)->subscriber_->OnContinuousTaskStop(taskCallbackInfoRef);
            }
            if ((*iter)->uid_ == continuousTaskCallbackInfo->GetCreatorUid()) {
                // 回调通知应用长时任务暂停
                BGTASK_LOGI("uid %{public}d is hap and uid is same, need notify suspend, suspendReason: %{public}d"
                    "suspendState: %{public}d", (*iter)->uid_, taskCallbackInfoRef.GetSuspendReason(),
                    taskCallbackInfoRef.GetSuspendState());
                (*iter)->subscriber_->OnContinuousTaskSuspend(taskCallbackInfoRef);
            }
        }
    }
}

void BgContinuousTaskMgr::NotifySubscribersTaskActive(
    const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo)
{
    const bool isNotStandby = !continuousTaskCallbackInfo->IsStandby();
    if (isNotStandby) {
        BackgroundTaskObserver::GetInstance().OnContinuousTaskStart(continuousTaskCallbackInfo);
    }
    const ContinuousTaskCallbackInfo& taskCallbackInfoRef = *continuousTaskCallbackInfo;
    for (auto iter = bgTaskSubscribers_.begin(); iter != bgTaskSubscribers_.end(); ++iter) {
        BGTASK_LOGD("continuous task active callback trigger");
        if (!(*iter)->isHap_ && (*iter)->subscriber_ && isNotStandby) {
            // 对SA来说，长时任务激活状态等同于注册长时任务，保持原有逻辑；功耗激活不回调SA
            (*iter)->subscriber_->OnContinuousTaskStart(taskCallbackInfoRef);
        } else if ((*iter)->isHap_ && (*iter)->subscriber_) {
            // 回调所有注册的subscriber
            if ((((*iter)->flag_ & SUBSCRIBER_BACKGROUND_TASK_STATE) > 0) && isNotStandby) {
                (*iter)->subscriber_->OnContinuousTaskStart(taskCallbackInfoRef);
            }
            if ((*iter)->uid_ == continuousTaskCallbackInfo->GetCreatorUid()) {
                // 回调通知应用长时任务激活
                BGTASK_LOGI("uid %{public}d is hap and uid is same, need notify active", (*iter)->uid_);
                (*iter)->subscriber_->OnContinuousTaskActive(taskCallbackInfoRef);
            }
        }
    }
}

void BgContinuousTaskMgr::ReportHisysEventTaskUpdate(const std::shared_ptr<ContinuousTaskRecord> &continuousTaskInfo)
{
    uint32_t addBgMode = continuousTaskInfo->addBgModes_;
    continuousTaskInfo->addBgModes_ = 0;
    if (addBgMode == 0) {
        HiSysEventWrite(HiviewDFX::HiSysEvent::Domain::BACKGROUND_TASK, "CONTINUOUS_TASK_APPLY",
            HiviewDFX::HiSysEvent::EventType::STATISTIC, "APP_UID", continuousTaskInfo->GetUid(),
            "APP_PID", continuousTaskInfo->GetPid(), "APP_NAME", continuousTaskInfo->GetBundleName(),
            "ABILITY", continuousTaskInfo->GetAbilityName(),
            "BGMODE", GetModeNumByTypeIds(continuousTaskInfo->bgModeIds_),
            "UIABILITY_IDENTITY", continuousTaskInfo->GetAbilityId());
        return;
    }
    int32_t appState = appOnForeground_.find(continuousTaskInfo->GetUid()) != appOnForeground_.end() ?
        static_cast<int32_t>(AppExecFwk::ApplicationState::APP_STATE_FOREGROUND) :
        static_cast<int32_t>(AppExecFwk::ApplicationState::APP_STATE_BACKGROUND);
    HiSysEventWrite(HiviewDFX::HiSysEvent::Domain::BACKGROUND_TASK, "CONTINUOUS_TASK_APPLY",
        HiviewDFX::HiSysEvent::EventType::STATISTIC, "APP_UID", continuousTaskInfo->GetUid(),
        "APP_PID", continuousTaskInfo->GetPid(), "APP_NAME", continuousTaskInfo->GetBundleName(),
        "ABILITY", continuousTaskInfo->GetAbilityName(),
        "BGMODE", GetModeNumByTypeIds(continuousTaskInfo->bgModeIds_),
        "UIABILITY_IDENTITY", continuousTaskInfo->GetAbilityId(),
        "ADD_BGMODE", addBgMode,
        "APP_STATE", appState);
}

void BgContinuousTaskMgr::ReportHisysEvent(ContinuousTaskEventTriggerType changeEventType,
    const std::shared_ptr<ContinuousTaskRecord> &continuousTaskInfo)
{
    switch (changeEventType) {
        case ContinuousTaskEventTriggerType::TASK_START:
            HiSysEventWrite(HiviewDFX::HiSysEvent::Domain::BACKGROUND_TASK, "CONTINUOUS_TASK_APPLY",
                HiviewDFX::HiSysEvent::EventType::STATISTIC, "APP_UID", continuousTaskInfo->GetUid(),
                "APP_PID", continuousTaskInfo->GetPid(), "APP_NAME", continuousTaskInfo->GetBundleName(),
                "ABILITY", continuousTaskInfo->GetAbilityName(),
                "BGMODE", GetModeNumByTypeIds(continuousTaskInfo->bgModeIds_),
                "UIABILITY_IDENTITY", continuousTaskInfo->GetAbilityId());
            break;
        case ContinuousTaskEventTriggerType::TASK_UPDATE:
            ReportHisysEventTaskUpdate(continuousTaskInfo);
            break;
        case ContinuousTaskEventTriggerType::TASK_CANCEL:
            HiSysEventWrite(HiviewDFX::HiSysEvent::Domain::BACKGROUND_TASK, "CONTINUOUS_TASK_CANCEL",
                HiviewDFX::HiSysEvent::EventType::STATISTIC, "APP_UID", continuousTaskInfo->GetUid(),
                "APP_PID", continuousTaskInfo->GetPid(), "APP_NAME", continuousTaskInfo->GetBundleName(),
                "ABILITY", continuousTaskInfo->GetAbilityName(),
                "BGMODE", GetModeNumByTypeIds(continuousTaskInfo->bgModeIds_),
                "UIABILITY_IDENTITY", continuousTaskInfo->GetAbilityId(), "STOP_REASON", continuousTaskInfo->reason_);
            break;
        default:
            break;
    }
}

void BgContinuousTaskMgr::OnContinuousTaskChanged(const std::shared_ptr<ContinuousTaskRecord> continuousTaskInfo,
    ContinuousTaskEventTriggerType changeEventType)
{
    if (continuousTaskInfo == nullptr) {
        BGTASK_LOGW("ContinuousTaskRecord is null");
        return;
    }

    auto continuousTaskCallbackInfo = MakeCallbackInfo(continuousTaskInfo);
    NotifySubscribers(changeEventType, continuousTaskCallbackInfo);
    ReportHisysEvent(changeEventType, continuousTaskInfo);
    ReportTaskAdjustEventByTask(continuousTaskInfo, changeEventType);
}

void BgContinuousTaskMgr::OnBundleInfoChanged(const std::string &action, const std::string &bundleName, int32_t uid,
    int32_t userId, int32_t appIndex)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    if (action == EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED
        || action == EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REMOVED
        || action == EventFwk::CommonEventSupport::COMMON_EVENT_BUNDLE_REMOVED
        || action == EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_FULLY_REMOVED
        || action == EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_CHANGED
        || action == EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_REPLACED) {
        cachedBundleInfos_.erase(uid);
        if (action == EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED) {
            return;
        }
        auto iterAuth = bannerNotificationRecord_.begin();
        while (iterAuth != bannerNotificationRecord_.end()) {
            if (iterAuth->second == nullptr || iterAuth->second->GetUserId() != userId ||
                iterAuth->second->GetBundleName() != bundleName || iterAuth->second->GetAppIndex() != appIndex) {
                iterAuth++;
                continue;
            }
            BGTASK_LOGI("bundleName: %{public}s, uid: %{public}d remove auth record.", bundleName.c_str(), uid);
            iterAuth = bannerNotificationRecord_.erase(iterAuth);
            RefreshAuthRecord();
        }
    } else if (action == EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_DATA_CLEARED) {
        cachedBundleInfos_.erase(uid);
        auto iter = continuousTaskInfosMap_.begin();
        while (iter != continuousTaskInfosMap_.end()) {
            if (iter->second == nullptr || iter->second->GetUid() != uid) {
                iter++;
                continue;
            }
            auto record = iter->second;
            record->reason_ = SYSTEM_CANCEL;
            OnContinuousTaskChanged(record, ContinuousTaskEventTriggerType::TASK_CANCEL);
            NotificationTools::GetInstance()->CancelNotification(
                record->GetNotificationLabel(), record->GetNotificationId());
            iter = continuousTaskInfosMap_.erase(iter);
            HandleAppContinuousTaskStop(uid);
            RefreshTaskRecord();
        }
    } else {
        BGTASK_LOGW("get unregister common event!");
        return;
    }
}

void BgContinuousTaskMgr::OnAccountsStateChanged(int32_t id)
{
    std::vector<int32_t> activatedOsAccountIds;
#ifdef HAS_OS_ACCOUNT_PART
    if (AccountSA::OsAccountManager::QueryActiveOsAccountIds(activatedOsAccountIds) != ERR_OK) {
        BGTASK_LOGE("query activated account failed");
        return;
    }
#else // HAS_OS_ACCOUNT_PART
    activatedOsAccountIds.push_back(DEFAULT_OS_ACCOUNT_ID);
    BGTASK_LOGI("there is no account part, use default id.");
#endif // HAS_OS_ACCOUNT_PART
    ClearBgOsAccountTask(activatedOsAccountIds);
}

void BgContinuousTaskMgr::ClearBgOsAccountTask(const std::vector<int32_t> &activatedOsAccountIds)
{
#ifdef HAS_OS_ACCOUNT_CAR
    ClearBgOsAccountTaskInCar();
#else // HAS_OS_ACCOUNT_CAR
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        auto idIter = find(activatedOsAccountIds.begin(), activatedOsAccountIds.end(), iter->second->GetUserId());
        if (idIter == activatedOsAccountIds.end()) {
            auto record = iter->second;
            record->reason_ = SYSTEM_CANCEL;
            OnContinuousTaskChanged(record, ContinuousTaskEventTriggerType::TASK_CANCEL);
            NotificationTools::GetInstance()->CancelNotification(
                record->GetNotificationLabel(), record->GetNotificationId());
            iter = continuousTaskInfosMap_.erase(iter);
            HandleAppContinuousTaskStop(record->uid_);
            RefreshTaskRecord();
        } else {
            iter++;
        }
    }
#endif // HAS_OS_ACCOUNT_CAR
}

#ifdef HAS_OS_ACCOUNT_CAR
void BgContinuousTaskMgr::ClearBgOsAccountTaskInCar()
{
    // 获取前台用户列表
    std::vector<AccountSA::ForegroundOsAccount> accounts;
    ErrCode errCode = AccountSA::OsAccountManager::GetForegroundOsAccounts(accounts);
    if (errCode != ERR_OK) {
        BGTASK_LOGE("GetForegroundOsAccounts failed");
        return;
    }
    BGTASK_LOGI("ForegroundOsAccounts size:%{public}lu", accounts.size());
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        int32_t userId = iter->second->GetUserId();
        auto findInForeground = [userId](const auto &target) {
            return userId == target.localId;
        };
        auto idIter = find_if(accounts.begin(), accounts.end(), findInForeground);
        if (idIter == accounts.end()) {
            auto record = iter->second;
            record->reason_ = SYSTEM_CANCEL;
            OnContinuousTaskChanged(record, ContinuousTaskEventTriggerType::TASK_CANCEL);
            NotificationTools::GetInstance()->CancelNotification(
                record->GetNotificationLabel(), record->GetNotificationId());
            iter = continuousTaskInfosMap_.erase(iter);
            HandleAppContinuousTaskStop(record->uid_);
            RefreshTaskRecord();
            BGTASK_LOGI("uid:%{public}d not in foreground OsAccounts, clear", record->uid_);
        } else {
            iter++;
        }
    }
}
#endif // HAS_OS_ACCOUNT_CAR

void BgContinuousTaskMgr::HandleAppContinuousTaskStop(int32_t uid)
{
    auto findUid = [uid](const auto &target) {
        return uid == target.second->GetUid();
    };
    auto findUidIter = find_if(continuousTaskInfosMap_.begin(), continuousTaskInfosMap_.end(), findUid);
    if (findUidIter != continuousTaskInfosMap_.end()) {
        return;
    }
    BGTASK_LOGI("All continuous task has stopped of uid: %{public}d, so notify related subsystem", uid);
    for (auto iter = bgTaskSubscribers_.begin(); iter != bgTaskSubscribers_.end(); iter++) {
        if (!(*iter)->isHap_ && (*iter)->subscriber_) {
            (*iter)->subscriber_->OnAppContinuousTaskStop(uid);
        }
    }
}

int32_t BgContinuousTaskMgr::RefreshTaskRecord()
{
    int32_t ret = DelayedSingleton<DataStorageHelper>::GetInstance()->RefreshTaskRecord(continuousTaskInfosMap_);
    if (ret != ERR_OK) {
        BGTASK_LOGE("refresh data failed");
        return ret;
    }
    return ERR_OK;
}

std::string BgContinuousTaskMgr::GetMainAbilityLabel(const std::string &bundleName, int32_t userId)
{
    BgTaskHiTraceChain traceChain(__func__);
    std::string mainAbilityLabel {""};
    AppExecFwk::BundleResourceInfo bundleResourceInfo;
    if (BundleManagerHelper::GetInstance()->GetBundleResourceInfo(bundleName,
        AppExecFwk::ResourceFlag::GET_RESOURCE_INFO_ALL, bundleResourceInfo)) {
        mainAbilityLabel = bundleResourceInfo.label;
    }
    return mainAbilityLabel;
}

std::string BgContinuousTaskMgr::GetNotificationText(const std::shared_ptr<ContinuousTaskRecord> record)
{
    auto iter = avSessionNotification_.find(record->uid_);
    bool isPublish = (iter != avSessionNotification_.end()) ? iter->second : false;
    BGTASK_LOGD("AVSession Notification isPublish: %{public}d", isPublish);
    std::string notificationText {""};
    CheckNotificationText(notificationText, record);
    return notificationText;
}

void BgContinuousTaskMgr::HandleRemoveTaskByMode(uint32_t mode)
{
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        auto record = iter->second;
        if (record->isFromWebview_ && CommonUtils::CheckExistMode(record->bgModeIds_, mode)) {
            BGTASK_LOGI("HandleVoipTaskRemove uid: %{public}d, bundleName: %{public}s, abilityName: %{public}s,"
                " bgModeId: %{public}d, abilityId: %{public}d", record->uid_, record->bundleName_.c_str(),
                record->abilityName_.c_str(), mode, record->abilityId_);
            record->reason_ = SYSTEM_CANCEL;
            OnContinuousTaskChanged(record, ContinuousTaskEventTriggerType::TASK_CANCEL);
            iter = continuousTaskInfosMap_.erase(iter);
            HandleAppContinuousTaskStop(record->uid_);
            RefreshTaskRecord();
            auto result = CancelNotification(record);
            BGTASK_LOGI("Cancel notification, uid: %{public}d, result: %{public}d", record->uid_, result);
        } else {
            iter++;
        }
    }
}

ErrCode BgContinuousTaskMgr::CheckModeSupportedPermission(const sptr<ContinuousTaskParam> &taskParam)
{
    int32_t specialModeSize = std::count(taskParam->bgModeIds_.begin(), taskParam->bgModeIds_.end(),
        BackgroundMode::SPECIAL_SCENARIO_PROCESSING);
    if (specialModeSize > 1) {
        return ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_ONLY_ALLOW_ONE_APPLICATION;
    }
    if (specialModeSize == 1 && taskParam->bgModeIds_.size() > 1) {
        return ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_CONFLICTS_WITH_OTHER_TASK;
    }
    if (!BundleManagerHelper::GetInstance()->CheckPermission(BGMODE_PERMISSION)) {
        BGTASK_LOGE("background mode permission is not passed");
        return ERR_BGTASK_PERMISSION_DENIED;
    }
    if (specialModeSize == 1 && taskParam->bgModeIds_.size() == 1) {
        int32_t callingUid = IPCSkeleton::GetCallingAppUid();
        std::string bundleName = BundleManagerHelper::GetInstance()->GetClientBundleName(callingUid);
        if (!DelayedSingleton<BgtaskConfig>::GetInstance()->IsSpecialExemptedQuatoApp(bundleName)) {
            uint64_t callingTokenId = IPCSkeleton::GetCallingTokenID();
            if (!CheckSpecialScenarioACLPermission(callingTokenId)) {
                BGTASK_LOGE("bundleName: %{public}s have no acl permission", bundleName.c_str());
                return ERR_BGTASK_CONTINUOUS_APP_NOT_HAVE_BGMODE_PERMISSION_SYSTEM;
            }
            uint64_t fullTokenId = IPCSkeleton::GetCallingFullTokenID();
            if (BundleManagerHelper::GetInstance()->IsSystemApp(fullTokenId)) {
                BGTASK_LOGE("bundleName: %{public}s is system app, cannot use acl permission", bundleName.c_str());
                return ERR_BGTASK_CONTINUOUS_SYSTEM_APP_NOT_SUPPORT_ACL;
            }
        }
#ifndef SUPPORT_AUTH
        return ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_NOTSUPPORT_DEVICE;
#endif
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::IsModeSupported(const sptr<ContinuousTaskParam> &taskParam)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }

    ErrCode result = CheckModeSupportedPermission(taskParam);
    if (result != ERR_OK) {
        return result;
    }
    uint64_t fullTokenId = IPCSkeleton::GetCallingFullTokenID();
    uint64_t callingTokenId = IPCSkeleton::GetCallingTokenID();
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    std::string bundleName = BundleManagerHelper::GetInstance()->GetClientBundleName(callingUid);
    handler_->PostSyncTask([this, callingTokenId, taskParam, bundleName, fullTokenId, &result]() {
        result = this->CheckTaskkeepingPermission(taskParam, callingTokenId, bundleName, fullTokenId);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return result;
}

ErrCode BgContinuousTaskMgr::CheckTaskkeepingPermission(const sptr<ContinuousTaskParam> &taskParam,
    uint64_t callingTokenId, const std::string &bundleName, uint64_t fullTokenId)
{
    if (DelayedSingleton<BgtaskConfig>::GetInstance()->IsTaskKeepingExemptedQuatoApp(bundleName) ||
        SUPPORT_TASK_KEEPING) {
        return ERR_OK;
    }
    if (!CommonUtils::CheckExistMode(taskParam->bgModeIds_, BackgroundMode::TASK_KEEPING)) {
        return ERR_OK;
    }
    if (BundleManagerHelper::GetInstance()->IsSystemApp(fullTokenId)) {
        BGTASK_LOGE("not support system app");
        if (BundleManagerHelper::GetInstance()->CheckACLPermission(BGMODE_PERMISSION_SYSTEM, callingTokenId)) {
            return ERR_BGTASK_CONTINUOUS_SYSTEM_APP_NOT_SUPPORT_ACL;
        } else {
            return ERR_BGTASK_KEEPING_TASK_VERIFY_ERR;
        }
    }
    if (!BundleManagerHelper::GetInstance()->CheckACLPermission(BGMODE_PERMISSION_SYSTEM, callingTokenId)) {
        BGTASK_LOGW("app have no acl permission");
        return ERR_BGTASK_CONTINUOUS_APP_NOT_HAVE_BGMODE_PERMISSION_SYSTEM;
    }
    BGTASK_LOGI("app have acl permission");
    return ERR_OK;
}

void BgContinuousTaskMgr::PostRemoveTaskByMode(uint32_t mode)
{
    BGTASK_LOGI("system ability die, remove taskmode:%{public}u", mode);
    auto task = [weak = weak_from_this(), mode]() {
        auto self = weak.lock();
        if (self) {
            self->HandleRemoveTaskByMode(mode);
        }
    };
    handler_->PostTask(task);
}

void BgContinuousTaskMgr::OnAddSystemAbility(int32_t systemAbilityId, const std::string& deviceId)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    if (systemAbilityId != ADVANCED_NOTIFICATION_SERVICE_ABILITY_ID) {
        return;
    }
    auto task = [weak = weak_from_this()]() {
        auto self = weak.lock();
        if (self) {
            self->ResendNotificationByAnsRestartInner();
        }
    };
    handler_->PostTask(task);
}

void BgContinuousTaskMgr::ResendNotificationByAnsRestartInner()
{
    for (auto &task : continuousTaskInfosMap_) {
        auto record = task.second;
        if (record == nullptr) {
            continue;
        }
        if (CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
            if (record->bgModeIds_.size() <= 1) {
                // 跳过单独的数据传输或没有任务
                continue;
            }
            SendLiveViewAndOtherNotification(record, true);
        } else {
            // 不含数据传输的普通通知
            SendContinuousTaskNotification(record);
        }
    }
    RefreshAuthRecord();
}

void BgContinuousTaskMgr::OnRemoveSystemAbility(int32_t systemAbilityId, const std::string& deviceId)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    switch (systemAbilityId) {
        case SA_ID_VOIP_CALL_MANAGER:
            PostRemoveTaskByMode(BackgroundMode::VOIP);
            break;
        case SA_ID_HEALTH_SPORT:
            PostRemoveTaskByMode(BackgroundMode::WORKOUT);
            break;
        case SA_ID_AAM_CONN:
            PostRemoveTaskByMode(BackgroundMode::AUDIO_PLAYBACK);
            break;
        case SA_ID_GAME_SERVICE:
            PostRemoveTaskByMode(BackgroundMode::NEARBY_DATA_TRANSFER);
            break;
        case USB_SYSTEM_ABILITY_ID:
            BgtaskDataMgr::GetInstance()->ClearAudioUsbDeviceInfo();
            break;
        default:
            break;
    }
}

ErrCode BgContinuousTaskMgr::DebugContinuousTaskInner(const sptr<ContinuousTaskParamForInner> &taskParam)
{
    if (!isSysReady_.load()) {
        return ERR_BGTASK_SYS_NOT_READY;
    }
    if (!taskParam) {
        return ERR_BGTASK_CHECK_TASK_PARAM;
    }
    if (taskParam->isStart_) {
        return StartBackgroundRunningForInner(taskParam, 0);
    }
    return StopBackgroundRunningForInner(taskParam, 0);
}

ErrCode BgContinuousTaskMgr::SendNotification(const std::shared_ptr<ContinuousTaskRecord> subRecord,
    std::shared_ptr<ContinuousTaskRecord> record, const std::string &appName, bool isSubNotification)
{
    std::string notificationText {""};
    ErrCode ret = CheckNotificationText(notificationText, subRecord);
    if (ret != ERR_OK) {
        return ret;
    }
    if (isSubNotification && notificationText.empty()) {
        return ERR_OK;
    }
    if (isSubNotification) {
        return NotificationTools::GetInstance()->PublishSubNotification(subRecord, appName,
            notificationText, bgTaskUid_, record);
    } else {
        return NotificationTools::GetInstance()->PublishMainNotification(subRecord, appName,
            notificationText, bgTaskUid_, record);
    }
}

std::shared_ptr<ContinuousTaskRecord> BgContinuousTaskMgr::CreateSubRecordForLiveView(
    const std::shared_ptr<ContinuousTaskRecord> &record)
{
    auto subRecord = std::make_shared<ContinuousTaskRecord>(record->bundleName_,
        record->abilityName_, record->uid_, record->pid_, record->bgModeId_);
    subRecord->wantAgent_ = record->wantAgent_;
    subRecord->abilityId_ = record->abilityId_;
    subRecord->continuousTaskId_ = record->continuousTaskId_;
    subRecord->isNewApi_ = record->isNewApi_;
    subRecord->isByRequestObject_ = true;
    subRecord->progressInfo_ = record->progressInfo_;
    subRecord->bgModeIds_.clear();
    subRecord->bgModeId_ = BackgroundMode::DATA_TRANSFER;
    subRecord->bgModeIds_.push_back(BackgroundMode::DATA_TRANSFER);
    subRecord->isByStartContinuousTask_ = record->isByStartContinuousTask_;
    return subRecord;
}

ErrCode BgContinuousTaskMgr::SendLiveViewAndOtherNotification(std::shared_ptr<ContinuousTaskRecord> record,
    bool isSendSub)
{
    if (continuousTaskText_.empty()) {
        BGTASK_LOGE("get notification prompt info failed, continuousTaskText_ is empty");
        return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
    }
    std::string appName {""};
    if (cachedBundleInfos_.find(record->uid_) != cachedBundleInfos_.end()) {
        appName = cachedBundleInfos_.at(record->uid_).appName_;
    }
    if (appName.empty()) {
        BGTASK_LOGE("appName is empty");
        return ERR_BGTASK_NOTIFICATION_VERIFY_FAILED;
    }
    if (CheckLiveViewInfo(record)) {
        BGTASK_LOGD("LiveView Notification isPublish. uid: %{public}d", record->uid_);
        return ERR_OK;
    }
    std::shared_ptr<ContinuousTaskRecord> subRecord = CreateSubRecordForLiveView(record);
    ErrCode ret = ERR_OK;
    if (!isSendSub) {
        ret = SendNotification(subRecord, record, appName, false);
        if (ret != ERR_OK) {
            return ret;
        }
    }
    subRecord->bgModeIds_.clear();
    for (size_t index = 0; index < record->bgModeIds_.size(); index++) {
        uint32_t mode = record->bgModeIds_[index];
        if (mode == BackgroundMode::DATA_TRANSFER) {
            continue;
        }
        subRecord->bgModeIds_.push_back(mode);
        if (index < record->bgSubModeIds_.size()) {
            uint32_t subMode = record->bgSubModeIds_[index];
            subRecord->bgSubModeIds_.push_back(subMode);
        }
    }
    subRecord->bgModeId_ = subRecord->bgModeIds_[0];
    ret = SendNotification(subRecord, record, appName, true);
    if (ret != ERR_OK) {
        if (record->GetNotificationId() != -1) {
            NotificationTools::GetInstance()->CancelNotification(record->GetNotificationLabel(),
                record->GetNotificationId());
        }
        return ret;
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::CheckSpecialModePermission(const sptr<ContinuousTaskParam> &taskParam)
{
    std::vector<uint32_t> backgroundTaskModesValue = taskParam->bgModeIds_;
    std::vector<uint32_t> backgroundTaskSubModesValue = taskParam->bgSubModeIds_;
    if (backgroundTaskModesValue.size() == 0 || backgroundTaskSubModesValue.size() == 0) {
        BGTASK_LOGE("backgroundTaskModesValue or backgroundTaskSubModesValue is empty.");
        return ERR_BGTASK_CONTINUOUS_MODE_OR_SUBMODE_IS_EMPTY;
    }
    int32_t specialModeSize = std::count(taskParam->bgModeIds_.begin(), taskParam->bgModeIds_.end(),
        BackgroundMode::SPECIAL_SCENARIO_PROCESSING);
    if (specialModeSize == 0) {
        BGTASK_LOGE("not have bgmode: special scenario process.");
        return ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_EMPTY;
    }
    if (specialModeSize > 1) {
        BGTASK_LOGE("mode: special scenario process must have only one.");
        return ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_ONLY_ALLOW_ONE_APPLICATION;
    }
    if (specialModeSize == 1 && taskParam->bgModeIds_.size() > 1) {
        return ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_CONFLICTS_WITH_OTHER_TASK;
    }
    for (const auto &subMode : backgroundTaskSubModesValue) {
        if (BackgroundTaskMode::GetSubModeTypeMatching(subMode) !=
            BackgroundTaskMode::MODE_SPECIAL_SCENARIO_PROCESSING) {
            return ERR_BGTASK_CONTINUOUS_MODE_OR_SUBMODE_TYPE_MISMATCH;
        }
    }
    if (!BundleManagerHelper::GetInstance()->CheckPermission(BGMODE_PERMISSION)) {
        BGTASK_LOGE("background mode permission is not passed");
        return ERR_BGTASK_PERMISSION_DENIED;
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::RequestAuthFromUser(const sptr<ContinuousTaskParam> &taskParam,
    const sptr<IExpiredCallback>& callback, int32_t &notificationId)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    if (!taskParam) {
        BGTASK_LOGE("continuous task param is null!");
        return ERR_BGTASK_CHECK_TASK_PARAM;
    }
    if (callback == nullptr) {
        BGTASK_LOGE("callback is nullptr");
        return ERR_BGTASK_CONTINUOUS_CALLBACK_NULL_OR_TYPE_ERR;
    }
    ErrCode ret = CheckSpecialModePermission(taskParam);
    if (ret != ERR_OK) {
        return ret;
    }
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    int32_t userId = -1;
#ifdef HAS_OS_ACCOUNT_PART
    AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(callingUid, userId);
#else // HAS_OS_ACCOUNT_PART
    GetOsAccountIdFromUid(callingUid, userId);
#endif // HAS_OS_ACCOUNT_PART
    pid_t callingPid = IPCSkeleton::GetCallingPid();
    std::string bundleName = BundleManagerHelper::GetInstance()->GetClientBundleName(callingUid);
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>(bundleName,
        "", callingUid, callingPid, taskParam->bgModeId_, true, taskParam->bgModeIds_);
    InitRecordParam(continuousTaskRecord, taskParam, userId);
    if (!DelayedSingleton<BgtaskConfig>::GetInstance()->IsSpecialExemptedQuatoApp(bundleName)) {
        uint64_t callingTokenId = IPCSkeleton::GetCallingTokenID();
        if (!CheckSpecialScenarioACLPermission(callingTokenId)) {
            BGTASK_LOGE("bundleName: %{public}s have no acl permission", bundleName.c_str());
            return ERR_BGTASK_CONTINUOUS_APP_NOT_HAVE_BGMODE_PERMISSION_SYSTEM;
        }
        if (continuousTaskRecord->isSystem_) {
            BGTASK_LOGE("bundleName: %{public}s is system app, cannot use acl permission", bundleName.c_str());
            return ERR_BGTASK_CONTINUOUS_SYSTEM_APP_NOT_SUPPORT_ACL;
        }
    }
#ifndef SUPPORT_AUTH
    BGTASK_LOGE("no support this device, uid: %{public}d", callingUid);
    return ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_NOTSUPPORT_DEVICE;
#endif
    int32_t apiVersion = taskParam->requestAuthApiVersion_;
    handler_->PostSyncTask([this, continuousTaskRecord, callback, &notificationId, &ret, apiVersion]() {
        ret = this->RequestAuthFromUserInner(continuousTaskRecord, callback, notificationId, apiVersion);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return ret;
}

ErrCode BgContinuousTaskMgr::CheckAuthParam(std::shared_ptr<ContinuousTaskRecord> record,
    const sptr<IExpiredCallback>& callback, int32_t apiVersion)
{
    auto findCallback = [&callback](const auto& callbackMap) {
        return callback->AsObject() == callbackMap.second->AsObject();
    };
    auto callbackIter = find_if(expiredCallbackMap_.begin(), expiredCallbackMap_.end(), findCallback);
    if (callbackIter != expiredCallbackMap_.end()) {
        BGTASK_LOGI("request auth form user, callback is already exists.");
        return ERR_BGTASK_CONTINUOUS_CALLBACK_EXISTS;
    }
    auto authRecord = [record](const auto &target) {
        return record->GetBundleName() == target.second->GetBundleName() &&
            record->GetUserId() == target.second->GetUserId() && record->GetAppIndex() == target.second->GetAppIndex();
    };
    auto authRecordIter = find_if(bannerNotificationRecord_.begin(), bannerNotificationRecord_.end(), authRecord);
    if (authRecordIter != bannerNotificationRecord_.end()) {
        int32_t authResult = authRecordIter->second->GetAuthResult();
        if (authResult == static_cast<int32_t>(UserAuthResult::NOT_SUPPORTED)) {
            BGTASK_LOGE("bundleName: %{public}s module.json not deploy special type.", record->bundleName_.c_str());
            return ERR_BGTASK_CONTINUOUS_NOT_DEPLOY_SPECIAL_SCENARIO_PROCESSING;
        }
        // 请求授权时，已经存在本次允许或始终允许授权记录，直接回调结果，API26添加用户拒绝时直接回调结果
        if (authResult == static_cast<int32_t>(UserAuthResult::GRANTED_ONCE) ||
            authResult == static_cast<int32_t>(UserAuthResult::GRANTED_ALWAYS) ||
            (apiVersion == API_VERSION_REQUEST_SPECIAL_USER_AUTH_BY_DIALOG &&
            authResult == static_cast<int32_t>(UserAuthResult::DENIED))) {
            callback->OnExpiredAuth(authResult);
            return ERR_BGTASK_CONTINUOUS_TRIGGER_CALLBACK;
        }
        BGTASK_LOGE("bundleName: %{public}s has banner notification or authorized.", record->bundleName_.c_str());
        return ERR_BGTASK_CONTINUOUS_BANNER_NOTIFICATION_EXIST_OR_AUTHORIZED;
    }
    if (apiVersion == API_VERSION_REQUEST_SPECIAL_USER_AUTH) {
        std::string appName = GetMainAbilityLabel(record->bundleName_, record->userId_);
        if (appName == "") {
            BGTASK_LOGE("get main ability label fail.");
            return ERR_BGTASK_CONTINUOUS_BANNER_NOTIFICATION_FAIL;
        }
        record->appName_ = appName;
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::RequestAuthFromUserInner(std::shared_ptr<ContinuousTaskRecord> record,
    const sptr<IExpiredCallback>& callback, int32_t &notificationId, int32_t apiVersion)
{
    ErrCode ret = CheckAuthParam(record, callback, apiVersion);
    if (ret != ERR_OK) {
        return ret;
    }
    std::shared_ptr<BannerNotificationRecord> bannerNotification = std::make_shared<BannerNotificationRecord>();
    bannerNotification->SetBundleName(record->bundleName_);
    bannerNotification->SetUid(record->uid_);
    bannerNotification->SetUserId(record->userId_);
    bannerNotification->SetAppIndex(record->appIndex_);
    notificationId = record->uid_;
    if (apiVersion == API_VERSION_REQUEST_SPECIAL_USER_AUTH_BY_DIALOG) {
        // API26检查是否属于不支持场景(未配置module.json)，是的话，直接回调不支持
        if (!CheckApplySpecial(record->bundleName_, record->userId_, false)) {
            int32_t authResult = static_cast<int32_t>(UserAuthResult::NOT_SUPPORTED);
            callback->OnExpiredAuth(authResult);
            BGTASK_LOGE("bundleName: %{public}s module.json not deploy special type.", record->bundleName_.c_str());
            return ERR_BGTASK_CONTINUOUS_NOT_DEPLOY_SPECIAL_SCENARIO_PROCESSING;
        }
    } else {
        std::string bannerContent {""};
        if (!FormatBannerNotificationContext(record->appName_, bannerContent)) {
            BGTASK_LOGE("bannerContent is empty.");
            return ERR_BGTASK_CONTINUOUS_BANNER_NOTIFICATION_FAIL;
        }
        bannerNotification->SetAppName(record->appName_);
        ret = NotificationTools::GetInstance()->PublishBannerNotification(bannerNotification, bannerContent,
            bgTaskUid_, bannerNotificationBtn_);
        if (ret != ERR_OK) {
            BGTASK_LOGE("uid: %{public}d send banner notification fail, code: %{public}d.", record->uid_, ret);
            return ERR_BGTASK_CONTINUOUS_BANNER_NOTIFICATION_FAIL;
        }
        notificationId = bannerNotification->GetNotificationId();
    }
    auto remote = callback->AsObject();
    std::string key = NotificationTools::GetInstance()->CreateBannerNotificationLabel(record->bundleName_,
        record->userId_, record->appIndex_);
    expiredCallbackMap_[key] = callback;
    if (authCallbackDeathRecipient_ != nullptr) {
        (void)remote->AddDeathRecipient(authCallbackDeathRecipient_);
    }
    BGTASK_LOGI("send permission dialog, label key: %{public}s", key.c_str());
    bannerNotificationRecord_.emplace(key, bannerNotification);
    HisysEventRequestAuth(bannerNotification);
    return RefreshAuthRecord();
}

bool BgContinuousTaskMgr::FormatBannerNotificationContext(const std::string &appName,
    std::string &bannerContent)
{
    AppExecFwk::BundleInfo bundleInfo;
    if (!BundleManagerHelper::GetInstance()->GetBundleInfo(BG_TASK_RES_BUNDLE_NAME,
        AppExecFwk::BundleFlag::GET_BUNDLE_WITH_ABILITIES, bundleInfo)) {
        BGTASK_LOGE("get background task res: %{public}s bundle info failed", BG_TASK_RES_BUNDLE_NAME);
        return false;
    }
    auto resourceManager = GetBundleResMgr(bundleInfo);
    if (resourceManager == nullptr) {
        BGTASK_LOGE("Get bgtask resource hap manager failed");
        return false;
    }
    for (const std::string &name : g_textBannerNotification) {
        resourceManager->GetStringFormatByName(bannerContent, name.c_str(), appName.c_str());
        if (bannerContent.empty()) {
            BGTASK_LOGE("get banner notification title text failed!");
            return false;
        }
        BGTASK_LOGI("get banner title text: %{public}s", bannerContent.c_str());
    }
    return true;
}

ErrCode BgContinuousTaskMgr::CheckSpecialScenarioAuth(int32_t appIndex, uint32_t &authResult, int32_t apiVersion)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    if (!BundleManagerHelper::GetInstance()->CheckPermission(BGMODE_PERMISSION)) {
        BGTASK_LOGE("background mode permission is not passed");
        return ERR_BGTASK_PERMISSION_DENIED;
    }
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    int32_t userId = -1;
#ifdef HAS_OS_ACCOUNT_PART
    AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(callingUid, userId);
#else // HAS_OS_ACCOUNT_PART
    GetOsAccountIdFromUid(callingUid, userId);
#endif // HAS_OS_ACCOUNT_PART
    std::string bundleName = BundleManagerHelper::GetInstance()->GetClientBundleName(callingUid);
    if (!DelayedSingleton<BgtaskConfig>::GetInstance()->IsSpecialExemptedQuatoApp(bundleName)) {
        uint64_t callingTokenId = IPCSkeleton::GetCallingTokenID();
        if (!CheckSpecialScenarioACLPermission(callingTokenId)) {
            BGTASK_LOGE("bundleName: %{public}s have no acl permission", bundleName.c_str());
            return ERR_BGTASK_CONTINUOUS_APP_NOT_HAVE_BGMODE_PERMISSION_SYSTEM;
        }
        uint64_t fullTokenId = IPCSkeleton::GetCallingFullTokenID();
        if (BundleManagerHelper::GetInstance()->IsSystemApp(fullTokenId)) {
            BGTASK_LOGE("bundleName: %{public}s is system app, cannot use acl permission", bundleName.c_str());
            return ERR_BGTASK_CONTINUOUS_SYSTEM_APP_NOT_SUPPORT_ACL;
        }
    }
#ifndef SUPPORT_AUTH
    BGTASK_LOGE("no support this device, uid: %{public}d", callingUid);
    return ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_NOTSUPPORT_DEVICE;
#endif
    ErrCode ret = ERR_OK;
    handler_->PostSyncTask([this, &authResult, bundleName, userId, appIndex, apiVersion, &ret]() {
        ret = this->CheckSpecialScenarioAuthInner(authResult, bundleName, userId, appIndex, apiVersion);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return ret;
}

ErrCode BgContinuousTaskMgr::CheckTaskAuthResult(const std::string &bundleName, int32_t userId, int32_t appIndex)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    ErrCode ret = ERR_OK;
    handler_->PostSyncTask([this, &ret, bundleName, userId, appIndex]() {
        ret = this->CheckTaskAuthResultInner(bundleName, userId, appIndex);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return ret;
}

ErrCode BgContinuousTaskMgr::CheckTaskAuthResultInner(const std::string &bundleName, int32_t userId, int32_t appIndex)
{
    auto authRecord = [bundleName, userId, appIndex](const auto &target) {
        return bundleName == target.second->GetBundleName() && userId == target.second->GetUserId() &&
            appIndex == target.second->GetAppIndex();
    };
    auto authRecordIter = find_if(bannerNotificationRecord_.begin(), bannerNotificationRecord_.end(), authRecord);
    if (authRecordIter == bannerNotificationRecord_.end()) {
        BGTASK_LOGE("bundleName: %{public}s, userId: %{public}d, appIndex: %{public}d no have auth record.",
            bundleName.c_str(), userId, appIndex);
        return ERR_BGTASK_CONTINUOUS_NOT_APPLY_AUTH_RECORD;
    }
    int32_t auth = authRecordIter->second->GetAuthResult();
    if (auth == static_cast<int32_t>(UserAuthResult::GRANTED_ONCE) ||
        auth == static_cast<int32_t>(UserAuthResult::GRANTED_ALWAYS)) {
        return ERR_OK;
    }
    return ERR_BGTASK_CONTINUOUS_AUTH_NOT_PERMITTED;
}

ErrCode BgContinuousTaskMgr::EnableContinuousTaskRequest(int32_t uid, bool isEnable)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    handler_->PostSyncTask([this, uid, isEnable]() {
            if (isEnable) {
                disableRequestUidList_.erase(uid);
            } else {
                disableRequestUidList_.insert(uid);
            }
            BGTASK_LOGD("EnableContinuousTaskRequest uid: %{public}d, isEnable: %{public}d", uid, isEnable);
        }, AppExecFwk::EventQueue::Priority::IMMEDIATE);

    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::CheckSpecialScenarioAuthInner(uint32_t &authResult, const std::string &bundleName,
    int32_t userId, int32_t appIndex, int32_t apiVersion)
{
    if (apiVersion == API_VERSION_CHECK_SPECIAL_USER_AUTH_RESULT && !CheckApplySpecial(bundleName, userId, false)) {
        // API26接口查询时，用户没有配置module.json，回调不支持
        authResult = static_cast<uint32_t>(UserAuthResult::NOT_SUPPORTED);
        return ERR_OK;
    }
    auto authRecord = [bundleName, userId, appIndex](const auto &target) {
        return bundleName == target.second->GetBundleName() && userId == target.second->GetUserId() &&
            appIndex == target.second->GetAppIndex();
    };
    auto authRecordIter = find_if(bannerNotificationRecord_.begin(), bannerNotificationRecord_.end(), authRecord);
    if (authRecordIter == bannerNotificationRecord_.end()) {
        if (apiVersion == API_VERSION_CHECK_SPECIAL_USER_AUTH_RESULT) {
            // API26接口查询时，没有记录则回调未操作
            authResult = static_cast<uint32_t>(UserAuthResult::NOT_DETERMINED);
            return ERR_OK;
        }
        BGTASK_LOGE("bundleName: %{public}s, userId: %{public}d, appIndex: %{public}d no have auth record.",
            bundleName.c_str(), userId, appIndex);
        return ERR_BGTASK_CONTINUOUS_NOT_APPLY_AUTH_RECORD;
    }
    int32_t auth = authRecordIter->second->GetAuthResult();
    authResult = static_cast<uint32_t>(auth);
    return ERR_OK;
}

AuthExpiredCallbackDeathRecipient::AuthExpiredCallbackDeathRecipient(const wptr<BackgroundTaskMgrService>& service)
    : service_(service) {}

AuthExpiredCallbackDeathRecipient::~AuthExpiredCallbackDeathRecipient() {}

void AuthExpiredCallbackDeathRecipient::OnRemoteDied(const wptr<IRemoteObject>& remote)
{
    auto service = service_.promote();
    if (service == nullptr) {
        BGTASK_LOGE("expired callback died, BackgroundTaskMgrService dead.");
        return;
    }
    service->HandleExpiredCallbackDeath(remote);
}

void BgContinuousTaskMgr::HandleAuthExpiredCallbackDeath(const wptr<IRemoteObject> &remote)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    if (remote == nullptr) {
        BGTASK_LOGE("expiredCallback death, remote in callback is null.");
        return;
    }
    handler_->PostSyncTask([this, remote]() {
        this->HandleAuthExpiredCallbackDeathInner(remote);
        }, AppExecFwk::EventQueue::Priority::HIGH);
}

void BgContinuousTaskMgr::HandleAuthExpiredCallbackDeathInner(const wptr<IRemoteObject> &remote)
{
    auto findAuthCallback = [&remote](const auto& callbackMap) {
        return callbackMap.second->AsObject() == remote;
    };
    auto authCallbackIter = find_if(expiredCallbackMap_.begin(), expiredCallbackMap_.end(), findAuthCallback);
    if (authCallbackIter == expiredCallbackMap_.end()) {
        BGTASK_LOGE("expiredCallback death, remote in callback not found.");
        return;
    }
    std::string key = authCallbackIter->first;
    expiredCallbackMap_.erase(authCallbackIter);
    auto findRecordIter = bannerNotificationRecord_.find(key);
    if (findRecordIter == bannerNotificationRecord_.end()) {
        BGTASK_LOGD("key: %{public}s no have auth record.", key.c_str());
        return;
    }
    int32_t notificationId = findRecordIter->second->GetNotificationId();
    if (notificationId != -1) {
        NotificationTools::GetInstance()->CancelNotification(key, notificationId);
    }
    bannerNotificationRecord_.erase(key);
    RefreshAuthRecord();
}

ErrCode BgContinuousTaskMgr::RefreshAuthRecord()
{
    int32_t ret = DelayedSingleton<DataStorageHelper>::GetInstance()->RefreshAuthRecord(bannerNotificationRecord_);
    if (ret != ERR_OK) {
        BGTASK_LOGE("refresh auth data failed.");
        return ret;
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::SetBackgroundTaskState(std::shared_ptr<BackgroundTaskStateInfo> taskParam)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    if (!taskParam) {
        BGTASK_LOGE("SetBackgroundTaskState task param is null!");
        return ERR_BGTASK_CHECK_TASK_PARAM;
    }
    if (taskParam->GetUserId() == -1 || taskParam->GetAppIndex() == -1 || taskParam->GetBundleName() == "" ||
        taskParam->GetUserAuthResult() >= static_cast<int32_t>(UserAuthResult::END) ||
        taskParam->GetUserAuthResult() < static_cast<int32_t>(UserAuthResult::NOT_SUPPORTED)) {
        BGTASK_LOGE("SetBackgroundTaskState task param is invaild!");
        return ERR_BGTASK_CONTINUOUS_BACKGROUND_TASK_PARAM_INVALID;
    }
    ErrCode result = ERR_OK;
    handler_->PostSyncTask([this, taskParam, &result]() {
        result = this->SetBackgroundTaskStateInner(taskParam);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return result;
}

ErrCode BgContinuousTaskMgr::SetBackgroundTaskStateInner(std::shared_ptr<BackgroundTaskStateInfo> taskParam)
{
    int32_t userId = taskParam->GetUserId();
    std::string bundleName = taskParam->GetBundleName();
    int32_t appIndex = taskParam->GetAppIndex();
    int32_t authResult = taskParam->GetUserAuthResult();
    auto findRecord = [userId, bundleName, appIndex](const auto &target) {
        return userId == target.second->GetUserId() && appIndex == target.second->GetAppIndex() &&
            bundleName == target.second->GetBundleName();
    };
    auto findRecordIter = find_if(bannerNotificationRecord_.begin(), bannerNotificationRecord_.end(), findRecord);
    std::string key = NotificationTools::GetInstance()->CreateBannerNotificationLabel(bundleName, userId, appIndex);
    if (findRecordIter == bannerNotificationRecord_.end()) {
        // 不存在，新增:例如直接在设置里关闭了权限开关
        std::shared_ptr<BannerNotificationRecord> bannerNotification = std::make_shared<BannerNotificationRecord>();
        bannerNotification->SetBundleName(bundleName);
        bannerNotification->SetUserId(userId);
        bannerNotification->SetAppIndex(appIndex);
        bannerNotification->SetAuthResult(authResult);
        BGTASK_LOGI("insert auth record, key: %{public}s, auth value: %{public}d.", key.c_str(), authResult);
        bannerNotificationRecord_.emplace(key, bannerNotification);
    } else {
        // 存在记录，直接更新
        BGTASK_LOGI("update auth record, bundleName: %{public}s, userId: %{public}d, appIndex: %{public}d,"
            " new auth value: %{public}d.", bundleName.c_str(), userId, appIndex, authResult);
        findRecordIter->second->SetAuthResult(authResult);
        auto callbackIter = expiredCallbackMap_.find(key);
        if (callbackIter != expiredCallbackMap_.end()) {
            callbackIter->second->OnExpiredAuth(authResult);
            auto remote = callbackIter->second->AsObject();
            if (remote != nullptr) {
                remote->RemoveDeathRecipient(authCallbackDeathRecipient_);
            }
            expiredCallbackMap_.erase(callbackIter);
        }
        int32_t notificationId = findRecordIter->second->GetNotificationId();
        if (notificationId != -1) {
            NotificationTools::GetInstance()->CancelNotification(key, notificationId);
        }
    }
    RefreshAuthRecord();
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::GetBackgroundTaskState(std::shared_ptr<BackgroundTaskStateInfo> taskParam,
    uint32_t &authResult)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    if (!taskParam) {
        BGTASK_LOGE("GetBackgroundTaskState task param is null!");
        return ERR_BGTASK_CHECK_TASK_PARAM;
    }
    if (taskParam->GetUserId() == -1 || taskParam->GetAppIndex() == -1 || taskParam->GetBundleName() == "") {
        BGTASK_LOGE("GetBackgroundTaskState task param is invaild!");
        return ERR_BGTASK_CONTINUOUS_BACKGROUND_TASK_PARAM_INVALID;
    }
    ErrCode result = ERR_OK;
    handler_->PostSyncTask([this, taskParam, &result, &authResult]() {
        result = this->GetBackgroundTaskStateInner(taskParam, authResult);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return result;
}

bool BgContinuousTaskMgr::CheckApplySpecial(const std::string &bundleName, int32_t &userId, bool checkPermission)
{
    AppExecFwk::BundleInfo bundleInfo;
    int32_t flag = static_cast<int32_t>(AppExecFwk::BundleFlag::GET_BUNDLE_WITH_ABILITIES) |
        static_cast<int32_t>(AppExecFwk::BundleFlag::GET_BUNDLE_WITH_REQUESTED_PERMISSION);
    if (!BundleManagerHelper::GetInstance()->GetBundleInfoByFlags(bundleName, flag, bundleInfo, userId)) {
        BGTASK_LOGW("get bundleName bundleInfo: %{public}s bundle info failed", bundleName.c_str());
        return false;
    }
    if (!DelayedSingleton<BgtaskConfig>::GetInstance()->IsSpecialExemptedQuatoApp(bundleName) && checkPermission) {
        // 不支持1：没权限、是系统应用
        int32_t oldPermissionSize = std::count(bundleInfo.reqPermissions.begin(), bundleInfo.reqPermissions.end(),
            BGMODE_PERMISSION_SYSTEM);
        int32_t newPermissionSize = std::count(bundleInfo.reqPermissions.begin(), bundleInfo.reqPermissions.end(),
            BGMODE_PERMISSION_SPECIAL_SCENARIO);
        if (oldPermissionSize == 0 && newPermissionSize == 0) {
            BGTASK_LOGW("bundleName: %{public}s not exempted, not have acl.", bundleName.c_str());
            return false;
        }
        if (bundleInfo.applicationInfo.isSystemApp) {
            BGTASK_LOGW("bundleName: %{public}s is system app not exempted.", bundleName.c_str());
            return false;
        }
    }
    // 不支持2：没有配置module
    uint32_t modeType = BG_MODE_INDEX_HEAD << (static_cast<uint32_t>(BackgroundMode::SPECIAL_SCENARIO_PROCESSING) - 1);
    for (auto abilityInfo : bundleInfo.abilityInfos) {
        if (abilityInfo.backgroundModes != INVALID_BGMODE) {
            if ((abilityInfo.backgroundModes & modeType) > 0) {
                return true;
            }
        }
    }
    BGTASK_LOGW("bundleName: %{public}s not exempted, not config special mode type.", bundleName.c_str());
    return false;
}


ErrCode BgContinuousTaskMgr::GetBackgroundTaskStateInner(std::shared_ptr<BackgroundTaskStateInfo> taskParam,
    uint32_t &authResult)
{
    std::string bundleName = taskParam->GetBundleName();
    if (DelayedSingleton<BgtaskConfig>::GetInstance()->IsMaliciousAppConfig(bundleName)) {
        BGTASK_LOGW("GetBackgroundTaskState bundleName: %{public}s is malicious app.", bundleName.c_str());
        authResult = static_cast<uint32_t>(UserAuthResult::NOT_SUPPORTED);
        return ERR_OK;
    }
    int32_t userId = taskParam->GetUserId();
    int32_t appIndex = taskParam->GetAppIndex();
    auto findRecord = [userId, bundleName, appIndex](const auto &target) {
        return userId == target.second->GetUserId() && appIndex == target.second->GetAppIndex() &&
            bundleName == target.second->GetBundleName();
    };
    auto findRecordIter = find_if(bannerNotificationRecord_.begin(), bannerNotificationRecord_.end(), findRecord);
    if (findRecordIter == bannerNotificationRecord_.end()) {
        authResult = static_cast<uint32_t>(UserAuthResult::NOT_DETERMINED);
        if (!CheckApplySpecial(bundleName, userId)) {
            authResult = static_cast<uint32_t>(UserAuthResult::NOT_SUPPORTED);
        }
        return ERR_OK;
    }
    authResult = static_cast<uint32_t>(findRecordIter->second->GetAuthResult());
    return ERR_OK;
}

void BgContinuousTaskMgr::SetLiveViewInfo(int32_t uid, bool isLiveViewPublish, const std::string &eventName)
{
    std::lock_guard<std::mutex> lock(liveViewInfoMutex_);
    if (isLiveViewPublish) {
        liveViewInfo_[uid].emplace(eventName);
    } else {
        liveViewInfo_[uid].erase(eventName);
        if (liveViewInfo_[uid].empty()) {
            liveViewInfo_.erase(uid);
        }
    }
}

bool BgContinuousTaskMgr::CheckOnlyNavigationOnlyLiveView(std::shared_ptr<ContinuousTaskRecord> record)
{
    if (CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::LOCATION) &&
        !CommonUtils::CheckExistOtherMode(record->bgModeIds_, BackgroundMode::LOCATION, g_liveViewTypes)) {
        BGTASK_LOGD("continuous task has NAVIGATION liveView");
        return true;
    }
    return false;
}

bool BgContinuousTaskMgr::CheckOnlyProgressLiveView(std::shared_ptr<ContinuousTaskRecord> record)
{
    if (CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::SPECIAL_SCENARIO_PROCESSING) &&
        !CommonUtils::CheckExistOtherMode(record->bgModeIds_,
            BackgroundMode::SPECIAL_SCENARIO_PROCESSING, g_liveViewTypes)) {
        BGTASK_LOGD("SPECIAL_SCENARIO_PROCESSING continuous task has PROGRESS liveView ");
        return true;
    }
    if (record->isByStartContinuousTask_ && record->progressInfo_ != nullptr &&
        CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::DATA_TRANSFER) &&
        !CommonUtils::CheckExistOtherMode(record->bgModeIds_, BackgroundMode::DATA_TRANSFER, g_liveViewTypes)) {
        BGTASK_LOGD("DATA_TRANSFER continuous task has PROGRESS liveView");
        return true;
    }
    return false;
}

bool BgContinuousTaskMgr::CheckNavigationAndProgressLiveView(std::shared_ptr<ContinuousTaskRecord> record)
{
    if (CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::AUDIO_RECORDING) ||
        CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::VOIP)) {
        return false;
    }
    if (CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::SPECIAL_SCENARIO_PROCESSING)) {
        BGTASK_LOGD("SPECIAL_SCENARIO_PROCESSING continuous task has PROGRESS and NAVIGATION liveView");
        return true;
    }
    if (CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::LOCATION)) {
        BGTASK_LOGD("LOCATION continuous task has PROGRESS and NAVIGATION liveView");
        return true;
    }
    if (record->isByStartContinuousTask_ && record->progressInfo_ != nullptr &&
        CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
        BGTASK_LOGD("DATA_TRANSFER continuous task has PROGRESS and NAVIGATION liveView");
        return true;
    }
    return false;
}

bool BgContinuousTaskMgr::CheckLiveViewInfo(std::shared_ptr<ContinuousTaskRecord> record)
{
    if (CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::USB_CONNECTION)) {
        bool liveViewState = BgtaskDataMgr::GetInstance()->CheckLiveViewInfoByUid(record->uid_);
        bool mediaControllerState = false;
        auto iter = avSessionNotification_.find(record->uid_);
        if (iter != avSessionNotification_.end()) {
            mediaControllerState = iter->second;
        }
        if ((liveViewState || mediaControllerState) &&
            !CommonUtils::CheckExistOtherMode(record->bgModeIds_, BackgroundMode::USB_CONNECTION, g_liveViewTypes)) {
            return true;
        }
        return false;
    }
    std::lock_guard<std::mutex> lock(liveViewInfoMutex_);
    auto iter = liveViewInfo_.find(record->uid_);
    if (iter == liveViewInfo_.end()) {
        return false;
    }
    const auto &eventNames = iter->second;
    bool hasNavigation = (eventNames.find(NAVIGATION) != eventNames.end());
    bool hasProgress = (eventNames.find(PROGRESS) != eventNames.end());
    if (hasNavigation && !hasProgress) {
        return CheckOnlyNavigationOnlyLiveView(record);
    }

    if (!hasNavigation && hasProgress) {
        return CheckOnlyProgressLiveView(record);
    }

    if (hasNavigation && hasProgress) {
        return CheckNavigationAndProgressLiveView(record);
    }
    return false;
}

void BgContinuousTaskMgr::CancelBgTaskNotificationInner(int32_t uid)
{
    for (const auto &task : continuousTaskInfosMap_) {
        if (!task.second || task.second->GetUid() != uid) {
            continue;
        }
        if (task.second->GetNotificationId() == -1) {
            continue;
        }
        if (CheckLiveViewInfo(task.second)) {
            NotificationTools::GetInstance()->CancelNotification(
                task.second->GetNotificationLabel(), task.second->GetNotificationId());
            task.second->notificationId_ = -1;
            if (task.second->subNotificationId_ != -1 && task.second->isByStartContinuousTask_) {
                NotificationTools::GetInstance()->CancelNotification(
                    task.second->subNotificationLabel_, task.second->subNotificationId_);
                task.second->subNotificationId_ = -1;
            }
            RefreshTaskRecord();
            BGTASK_LOGI("uid: %{public}d has live view notification , cancel continuous notification", uid);
            continue;
        }
    }
}

void BgContinuousTaskMgr::CancelBgTaskNotification(int32_t uid)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }

    handler_->PostSyncTask([this, uid]() {
        this->CancelBgTaskNotificationInner(uid);
        }, AppExecFwk::EventQueue::Priority::HIGH);
}

void BgContinuousTaskMgr::SendNotificationByLiveViewCancelInner(int32_t uid)
{
    for (const auto &task : continuousTaskInfosMap_) {
        auto record = task.second;
        if (!record || record->GetUid() != uid) {
            continue;
        }
        if (record->GetNotificationId() == -1) {
            if (record->isByStartContinuousTask_ && record->bgModeIds_.size() > 1 &&
                CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
                SendLiveViewAndOtherNotification(record);
            } else {
                SendContinuousTaskNotification(record);
            }
            RefreshTaskRecord();
        }
    }
}

void BgContinuousTaskMgr::SendNotificationByLiveViewCancel(int32_t uid)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }

    handler_->PostTask([this, uid]() {
        this->SendNotificationByLiveViewCancelInner(uid);
        }, LIVE_VIEW_CANCEL_NOTIFY_DELAY_TIME);
}

ErrCode BgContinuousTaskMgr::OnBackup(MessageParcel& data, MessageParcel& reply)
{
    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::OnBackup");
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    DumpAuthRecordInfo(bannerNotificationRecord_);
    return DelayedSingleton<DataStorageHelper>::GetInstance()->OnBackup(data, reply);
}

ErrCode BgContinuousTaskMgr::OnRestore(MessageParcel& data, MessageParcel& reply)
{
    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::OnRestore");
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    ErrCode ret;
    handler_->PostSyncTask([this, &data, &reply, &ret]() {
        ret = DelayedSingleton<DataStorageHelper>::GetInstance()->OnRestore(
            data, reply, this->bannerNotificationRecord_);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    DumpAuthRecordInfo(bannerNotificationRecord_);
    return ret;
}

void BgContinuousTaskMgr::DumpAuthRecordInfo(
    std::unordered_map<std::string, std::shared_ptr<BannerNotificationRecord>>& allRecord)
{
    std::stringstream stream;
    if (allRecord.empty()) {
        BGTASK_LOGI("allRecord is empty");
        return;
    }
    for (const auto &iter : allRecord) {
        auto record = iter.second;
        stream.str("");
        stream.clear();
        stream << "authRecordInfo:bundleName:" << record->GetBundleName() << ", ";
        stream << "userId:" << record->GetUserId() << ", ";
        stream << "authResult:" << record->GetAuthResult();
        stream << "\n";
        BGTASK_LOGI("%{public}s", stream.str().c_str());
    }
}

ErrCode BgContinuousTaskMgr::GetAllContinuousTasksBySystem(std::vector<std::shared_ptr<ContinuousTaskInfo>> &list)
{
    HitraceScoped traceScoped(HITRACE_TAG_OHOS,
        "BackgroundTaskManager::ContinuousTask::Service::GetAllContinuousTasks");
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    ErrCode ret = ERR_OK;
    handler_->PostSyncTask([this, &list, &ret]() {
        ret = this->GetAllContinuousTasksInner(-1, list, false, true);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return ret;
}

void BgContinuousTaskMgr::OnBundleResourcesChanged()
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
    }
    handler_->PostSyncTask([this]() {
        this->OnBundleResourcesChangedInner();
        }, AppExecFwk::EventQueue::Priority::HIGH);
}

bool BgContinuousTaskMgr::InitSubNotificationRecord(const std::shared_ptr<ContinuousTaskRecord> record,
    std::shared_ptr<ContinuousTaskRecord> subRecord)
{
    if (record == nullptr || subRecord == nullptr) {
        BGTASK_LOGE("record or subRecord is null.");
        return false;
    }
    subRecord->bgModeIds_.clear();
    subRecord->bgSubModeIds_.clear();
    for (size_t index = 0; index < record->bgModeIds_.size(); index++) {
        uint32_t mode = record->bgModeIds_[index];
        if (mode == BackgroundMode::DATA_TRANSFER) {
            continue;
        }
        subRecord->bgModeIds_.push_back(mode);
        if (index < record->bgSubModeIds_.size()) {
            uint32_t subMode = record->bgSubModeIds_[index];
            subRecord->bgSubModeIds_.push_back(subMode);
        }
    }
    if (!subRecord->bgSubModeIds_.empty()) {
        subRecord->bgModeId_ = subRecord->bgModeIds_[0];
    }
    return true;
}

void BgContinuousTaskMgr::OnBundleResourcesChangedInner()
{
    GetNotificationPrompt();
    cachedBundleInfos_.clear();
    std::map<std::string, std::pair<std::string, std::string>> newPromptInfos;
    auto iter = continuousTaskInfosMap_.begin();
    while (iter != continuousTaskInfosMap_.end()) {
        auto record = iter->second;
        if (record->subNotificationId_ != -1 && record->subNotificationLabel_ != "") {
            // 长时任务存在子通知时（data_transfer+其他类型）
            std::shared_ptr<ContinuousTaskRecord> subRecord = std::make_shared<ContinuousTaskRecord>(*record);
            if (!InitSubNotificationRecord(record, subRecord)) {
                iter++;
                continue;
            }
            std::string appName = GetMainAbilityLabel(record->bundleName_, record->userId_);
            std::string subNotificationText {""};
            ErrCode ret = CheckNotificationText(subNotificationText, subRecord);
            if (ret == ERR_OK && subNotificationText != "") {
                newPromptInfos.emplace(record->subNotificationLabel_, std::make_pair(appName, subNotificationText));
            }
        } else if (!CommonUtils::CheckExistMode(record->bgModeIds_, BackgroundMode::DATA_TRANSFER)) {
            std::string mainAbilityLabel = GetMainAbilityLabel(record->bundleName_, record->userId_);
            std::string notificationText = GetNotificationText(record);
            newPromptInfos.emplace(record->notificationLabel_, std::make_pair(mainAbilityLabel, notificationText));
        }
        iter++;
    }
    NotificationTools::GetInstance()->RefreshContinuousNotifications(newPromptInfos, bgTaskUid_);
    // 语言切换，刷新横幅通知
    for (const auto &iter : bannerNotificationRecord_) {
        std::string bannerNotificationText {""};
        std::string appName = GetMainAbilityLabel(iter.second->GetBundleName(), iter.second->GetUserId());
        iter.second->SetAppName(appName);
        int32_t uid = iter.second->GetUid();
        if (!FormatBannerNotificationContext(appName, bannerNotificationText)) {
            BGTASK_LOGE("get banner notification text fail, uid: %{public}d", uid);
            continue;
        }
        std::string bannerNotificationLabel = iter.second->GetNotificationLabel();
        BGTASK_LOGI("bannerNotificationLabel: %{public}s, mainAbilityLabel: %{public}s, "
            "notificationText: %{public}s,", bannerNotificationLabel.c_str(), appName.c_str(),
            bannerNotificationText.c_str());
        std::map<std::string, std::pair<std::string, std::string>> newBannerPromptInfos;
        newBannerPromptInfos.emplace(bannerNotificationLabel, std::make_pair(appName, bannerNotificationText));
        NotificationTools::GetInstance()->RefreshBannerNotifications(bannerNotificationBtn_, newBannerPromptInfos,
            iter.second, bgTaskUid_);
    }
}

ErrCode BgContinuousTaskMgr::GetAllContinuousTaskApps(std::vector<std::shared_ptr<ContinuousTaskCallbackInfo>> &list)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    ErrCode result = ERR_OK;
    handler_->PostSyncTask([this, &list, &result]() {
        result = this->GetContinuousTaskAppsInner(list, -1, true);
        }, AppExecFwk::EventQueue::Priority::HIGH);

    return result;
}

ErrCode BgContinuousTaskMgr::SendNotificationByDeteTask(const std::set<std::string> &taskKeys)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    ErrCode result = ERR_OK;
    handler_->PostSyncTask([this, &taskKeys, &result]() {
        result = this->SendNotificationByDeteTaskInner(taskKeys);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return result;
}

ErrCode BgContinuousTaskMgr::SendNotificationByDeteTaskInner(const std::set<std::string> &taskKeys)
{
    for (const auto &key : taskKeys) {
        auto iter = continuousTaskInfosMap_.find(key);
        if (iter == continuousTaskInfosMap_.end()) {
            continue;
        }
        int32_t uid = iter->second->GetUid();
        avSessionNotification_[uid] = false;

        auto task = [weak = weak_from_this(), key, uid]() {
            auto self = weak.lock();
            if (self) {
                self->SendNotificationByDeteTaskDelay(key, uid);
            }
        };
        handler_->PostTask(task, GetAudioNotifyTaskName(uid), NOTIFY_AUDIO_PLAYBACK_DELAY_TIME);
        std::lock_guard<std::mutex> lock(delayTasksMutex_);
        delayTasks_.insert(uid);
    }
    return ERR_OK;
}

void BgContinuousTaskMgr::SendNotificationByDeteTaskDelay(const std::string &taskKey, int32_t uid)
{
    {
        std::lock_guard<std::mutex> lock(delayTasksMutex_);
        delayTasks_.erase(uid);
    }
    auto iter = continuousTaskInfosMap_.find(taskKey);
    if (iter == continuousTaskInfosMap_.end()) {
        return;
    }
    HandleActiveNotification(iter->second);
}

void BgContinuousTaskMgr::OnPermissionDialogButtonClickInner(int32_t authResult, int32_t bundleUid,
    const std::string &bundleName, int32_t appIndex)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready.");
        return;
    }
    if (authResult < static_cast<int32_t>(UserAuthResult::DENIED) ||
        authResult >= static_cast<int32_t>(UserAuthResult::END)) {
        BGTASK_LOGE("param auth type is invalid.");
        return;
    }
    int32_t userId = -1;
#ifdef HAS_OS_ACCOUNT_PART
    AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(bundleUid, userId);
#else // HAS_OS_ACCOUNT_PART
    GetOsAccountIdFromUid(bundleUid, userId);
#endif // HAS_OS_ACCOUNT_PART
    std::string key = NotificationTools::GetInstance()->CreateBannerNotificationLabel(bundleName,
        userId, appIndex);
    auto authRecordIter = bannerNotificationRecord_.find(key);
    if (authRecordIter == bannerNotificationRecord_.end()) {
        BGTASK_LOGE("uid: %{public}d, bundleName: %{public}s, appIndex: %{public}d no have auth record.",
            bundleUid, bundleName.c_str(), appIndex);
        return;
    }
    authRecordIter->second->SetAuthResult(authResult);
    RefreshAuthRecord();
    // 触发回调
    auto callbackIter = expiredCallbackMap_.find(key);
    if (callbackIter != expiredCallbackMap_.end()) {
        callbackIter->second->OnExpiredAuth(authResult);
        auto remote = callbackIter->second->AsObject();
        if (remote != nullptr) {
            remote->RemoveDeathRecipient(authCallbackDeathRecipient_);
        }
        expiredCallbackMap_.erase(callbackIter);
    } else {
        BGTASK_LOGE("request expired, callback not found.");
    }
}

ErrCode BgContinuousTaskMgr::RemoveAuthRecord(const sptr<ContinuousTaskParam> &taskParam)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    if (!taskParam || taskParam->bgModeIds_.empty()) {
        BGTASK_LOGE("continuous task param is null!");
        return ERR_BGTASK_CHECK_TASK_PARAM;
    }
    int32_t callingUid = IPCSkeleton::GetCallingAppUid();
    int32_t userId = -1;
#ifdef HAS_OS_ACCOUNT_PART
    AccountSA::OsAccountManager::GetOsAccountLocalIdFromUid(callingUid, userId);
#else // HAS_OS_ACCOUNT_PART
    GetOsAccountIdFromUid(callingUid, userId);
#endif // HAS_OS_ACCOUNT_PART
    pid_t callingPid = IPCSkeleton::GetCallingPid();
    std::string bundleName = BundleManagerHelper::GetInstance()->GetClientBundleName(callingUid);
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>(bundleName,
        "", callingUid, callingPid, taskParam->bgModeId_, true, taskParam->bgModeIds_);
    InitRecordParam(record, taskParam, userId);
    ErrCode ret = ERR_OK;
    handler_->PostSyncTask([this, record, &ret]() {
        ret = this->RemoveAuthRecordInner(record);
        }, AppExecFwk::EventQueue::Priority::HIGH);
    return ret;
}

ErrCode BgContinuousTaskMgr::RemoveAuthRecordInner(const std::shared_ptr<ContinuousTaskRecord> record)
{
    std::string key = NotificationTools::GetInstance()->CreateBannerNotificationLabel(record->bundleName_,
        record->userId_, record->appIndex_);
    auto authRecordIter = bannerNotificationRecord_.find(key);
    if (authRecordIter != bannerNotificationRecord_.end()) {
        BGTASK_LOGI("uid: %{public}d, bundleName: %{public}s, appIndex: %{public}d remove auth record.",
            record->uid_, record->bundleName_.c_str(), record->appIndex_);
        bannerNotificationRecord_.erase(key);
        RefreshAuthRecord();
    }
    auto callbackIter = expiredCallbackMap_.find(key);
    if (callbackIter != expiredCallbackMap_.end()) {
        auto remote = callbackIter->second->AsObject();
        if (remote != nullptr) {
            remote->RemoveDeathRecipient(authCallbackDeathRecipient_);
        }
        expiredCallbackMap_.erase(callbackIter);
    }
    return ERR_OK;
}

ErrCode BgContinuousTaskMgr::NotifyAudioStart(const int32_t uid)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return ERR_BGTASK_SYS_NOT_READY;
    }
    auto self = shared_from_this();
    auto task = [self, uid]() {
        if (self) {
            self->NotifyAudioStartInner(uid);
        }
    };
    handler_->PostTask(task);
    return ERR_OK;
}

void BgContinuousTaskMgr::NotifyAudioStartInner(const int32_t uid)
{
    auto findTask = [uid](const auto &target) {
        return uid == target.second->uid_ && !target.second->audioPlayState_ && target.second->notificationId_ >= 0;
    };
    auto findTaskIter = find_if(continuousTaskInfosMap_.begin(), continuousTaskInfosMap_.end(), findTask);
    if (findTaskIter == continuousTaskInfosMap_.end()) {
        return;
    }
    string appName = GetMainAbilityLabel(findTaskIter->second->bundleName_, findTaskIter->second->userId_);
    if (appName == "") {
        BGTASK_LOGE("bundleName: %{public}s get app name fail.", findTaskIter->second->bundleName_.c_str());
        return;
    }
    std::map<std::string, std::pair<std::string, std::string>> newPromptInfos;
    for (const auto &task : continuousTaskInfosMap_) {
        if (!task.second) {
            continue;
        }
        if (task.second->audioPlayState_ || task.second->notificationId_ == -1 || task.second->uid_ != uid) {
            continue;
        }
        uint32_t index = GetBgModeNameIndex(BackgroundMode::AUDIO_PLAYBACK, task.second->isNewApi_);
        if (index >= continuousTaskText_.size()) {
            BGTASK_LOGE("index: %{public}d is invaild.", index);
            return;
        }
        std::string notificationText = continuousTaskText_.at(index);
        if (notificationText == "") {
            BGTASK_LOGE("notificationText is null.");
            return;
        }
        task.second->audioPlayState_ = true;
        newPromptInfos.emplace(task.second->notificationLabel_, std::make_pair(appName, notificationText));
    }
    if (!newPromptInfos.empty()) {
        NotificationTools::GetInstance()->RefreshContinuousNotifications(newPromptInfos, bgTaskUid_);
        RefreshTaskRecord();
    }
}

ErrCode BgContinuousTaskMgr::CancelNotification(const std::shared_ptr<ContinuousTaskRecord> continuousTaskInfo)
{
    ErrCode result = ERR_OK;
    int32_t notificationId = continuousTaskInfo->GetNotificationId();
    if (notificationId != -1) {
        std::string notificationLabel = continuousTaskInfo->GetNotificationLabel();
        auto findNotification = [notificationId, notificationLabel](const auto &target) {
            return notificationId == target.second->notificationId_ &&
                notificationLabel == target.second->notificationLabel_;
        };
        auto findNotificationIter = find_if(continuousTaskInfosMap_.begin(), continuousTaskInfosMap_.end(),
            findNotification);
        if (findNotificationIter == continuousTaskInfosMap_.end()) {
            result = NotificationTools::GetInstance()->CancelNotification(notificationLabel, notificationId);
            int32_t subNotificationId = continuousTaskInfo->GetSubNotificationId();
            if (subNotificationId != -1 && continuousTaskInfo->isByRequestObject_) {
                std::string subNotificationLabel = continuousTaskInfo->GetSubNotificationLabel();
                result = NotificationTools::GetInstance()->CancelNotification(subNotificationLabel, subNotificationId);
            }
        }
    }
    return result;
}

void BgContinuousTaskMgr::OnBannerNotificationActionButtonClick(const int32_t buttonType,
    const int32_t uid, const std::string &label)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    handler_->PostSyncTask([this, buttonType, uid, label]() {
        this->OnBannerNotificationActionButtonClickInner(buttonType, uid, label);
        }, AppExecFwk::EventQueue::Priority::HIGH);
}

void BgContinuousTaskMgr::OnBannerNotificationActionButtonClickInner(const int32_t buttonType,
    const int32_t uid, const std::string &label)
{
    BGTASK_LOGI("banner notification click, label key: %{public}s!", label.c_str());
    auto iter = bannerNotificationRecord_.find(label);
    if (iter == bannerNotificationRecord_.end()) {
        return;
    }
    auto record = iter->second;
    if (buttonType == BGTASK_BANNER_NOTIFICATION_BTN_ALLOW_TIME) {
        BGTASK_LOGI("user click allow time, uid: %{public}d", uid);
        record->SetAuthResult(UserAuthResult::GRANTED_ONCE);
    } else if (buttonType == BGTASK_BANNER_NOTIFICATION_BTN_ALLOW_ALLOWED) {
        BGTASK_LOGI("user click allow allowed, uid: %{public}d", uid);
        record->SetAuthResult(UserAuthResult::GRANTED_ALWAYS);
    } else {
        BGTASK_LOGW("banner notification action, button type: %{public}d, uid: %{public}d", buttonType, uid);
        return;
    }
    RefreshAuthRecord();
    // 点击授权按钮后，取消通知
    int32_t notificationId = record->GetNotificationId();
    std::string notificationLabel = record->GetNotificationLabel();
    if (notificationId != -1 && notificationLabel != "") {
        NotificationTools::GetInstance()->CancelNotification(notificationLabel, notificationId);
    }
    // 触发回调
    auto callbackIter = expiredCallbackMap_.find(notificationLabel);
    if (callbackIter != expiredCallbackMap_.end()) {
        BGTASK_LOGI("click banner notificationId: %{public}d, trigger callback.", notificationId);
        int32_t authResult = record->GetAuthResult();
        callbackIter->second->OnExpiredAuth(authResult);
        auto remote = callbackIter->second->AsObject();
        if (remote != nullptr) {
            remote->RemoveDeathRecipient(authCallbackDeathRecipient_);
        }
        expiredCallbackMap_.erase(callbackIter);
    } else {
        BGTASK_LOGE("request expired, callback not found.");
    }
}

void BgContinuousTaskMgr::GetLiveViewAndMediaControllerByUid(int32_t uid, bool &liveViewState,
    bool &mediaControllerState)
{
    liveViewState = BgtaskDataMgr::GetInstance()->CheckLiveViewInfoByUid(uid);
    auto iter = avSessionNotification_.find(uid);
    if (iter != avSessionNotification_.end()) {
        mediaControllerState = iter->second;
    }
    bool audioUsbDeviceConnectionState = BgtaskDataMgr::GetInstance()->CheckAudioUsbDeviceByUid(uid);
    mediaControllerState = mediaControllerState || audioUsbDeviceConnectionState;
}

void BgContinuousTaskMgr::ReportTaskAdjustEventByUid(int32_t uid)
{
    if (!CheckReportTaskAdjustEvent(uid)) {
        return;
    }
    bool liveViewState = false;
    bool mediaControllerState = false;
    GetLiveViewAndMediaControllerByUid(uid, liveViewState, mediaControllerState);
    nlohmann::json payload = nlohmann::json::object();
    payload["uid"] = uid;
    payload["liveViewState"] = liveViewState;
    payload["mediaControllerState"] = mediaControllerState;
    std::map<pid_t, std::set<uint32_t>> pidModeMap;
    for (const auto &task : continuousTaskInfosMap_) {
        if (task.second == nullptr || task.second->GetUid() != uid) {
            continue;
        }
        pid_t pid = task.second->pid_;
        const auto bgModeIds = task.second->bgModeIds_;
        auto &modeSet = pidModeMap[pid];
        for (uint32_t mode : bgModeIds) {
            modeSet.insert(mode);
        }
    }
    ReportTaskAdjustEvent(pidModeMap, payload);
}

void BgContinuousTaskMgr::ReportTaskAdjustEventByTask(const std::shared_ptr<ContinuousTaskRecord> record,
    ContinuousTaskEventTriggerType changeEventType)
{
    bool liveViewState = false;
    bool mediaControllerState = false;
    GetLiveViewAndMediaControllerByUid(record->uid_, liveViewState, mediaControllerState);
    nlohmann::json payload = nlohmann::json::object();
    payload["uid"] = record->uid_;
    payload["liveViewState"] = liveViewState;
    payload["mediaControllerState"] = mediaControllerState;
    std::map<pid_t, std::set<uint32_t>> pidModeMap;
    std::string taskInfoMapKey = std::to_string(record->uid_) + SEPARATOR + record->abilityName_ +
        SEPARATOR + std::to_string(record->abilityId_);
    if (record->isByRequestObject_) {
        taskInfoMapKey += SEPARATOR + std::to_string(record->continuousTaskId_);
    }
    for (const auto &task : continuousTaskInfosMap_) {
        if (task.second == nullptr || task.second->GetUid() != record->uid_) {
            continue;
        }
        pid_t pid = task.second->pid_;
        auto bgModeIds = task.second->bgModeIds_;
        auto &modeSet = pidModeMap[pid];
        if (task.first == taskInfoMapKey) {
            if (changeEventType == ContinuousTaskEventTriggerType::TASK_CANCEL ||
                changeEventType == ContinuousTaskEventTriggerType::TASK_SUSPEND) {
                continue;
            } else if (changeEventType == ContinuousTaskEventTriggerType::TASK_UPDATE) {
                bgModeIds = record->bgModeIds_;
            }
        }
        for (uint32_t mode : bgModeIds) {
            modeSet.insert(mode);
        }
    }
    ReportTaskAdjustEvent(pidModeMap, payload);
}

void BgContinuousTaskMgr::ReportTaskAdjustEvent(const std::map<pid_t, std::set<uint32_t>> &pidModeMap,
    nlohmann::json &payload)
{
    auto pidForModes = nlohmann::json::array();
    for (auto &[pid, modeSet] : pidModeMap) {
        nlohmann::json item;
        nlohmann::json modes = nlohmann::json::array();
        for (uint32_t mode : modeSet) {
            modes.push_back(mode);
        }
        item[std::to_string(pid)] = modes;
        pidForModes.push_back(item);
    }
    payload["pidForModes"] = pidForModes;
    BGTASK_LOGD("ReportTaskAdjustEvent info: %{public}s",
        payload.dump(-1, ' ', false, nlohmann::detail::error_handler_t::replace).c_str());
    ReportDataInProcess(ResourceSchedule::ResType::RES_TYPE_BGTASK_ADJUST_EVENT, -1, payload);
}

bool BgContinuousTaskMgr::CheckReportTaskAdjustEvent(int32_t uid)
{
    const std::vector<uint32_t> checkMode = {
        BackgroundMode::USB_CONNECTION
    };
    for (const auto &task : continuousTaskInfosMap_) {
        if (task.second == nullptr || task.second->GetUid() != uid) {
            continue;
        }
        const std::vector<uint32_t> bgModeIds = task.second->bgModeIds_;
        if (CommonUtils::CheckApplyMode(checkMode, bgModeIds)) {
            return true;
        }
    }
    return false;
}

void BgContinuousTaskMgr::HandleReportAdjustEvent(int32_t uid)
{
    if (!isSysReady_.load()) {
        BGTASK_LOGW("manager is not ready");
        return;
    }
    auto task = [weak = weak_from_this(), uid] {
        auto self = weak.lock();
        if (self) {
            self->ReportTaskAdjustEventByUid(uid);
        }
    };
    handler_->PostTask(task);
}

void BgContinuousTaskMgr::HisysEventRequestAuth(const std::shared_ptr<BannerNotificationRecord> authRecord)
{
    if (authRecord == nullptr) {
        return;
    }
    HiSysEventWrite(HiviewDFX::HiSysEvent::Domain::BACKGROUND_TASK, "BGTASK_ERR",
        HiviewDFX::HiSysEvent::EventType::STATISTIC,
        "APP_UID", std::vector<int32_t>{authRecord->GetUid()},
        "APP_PID", std::vector<int32_t>{authRecord->GetUserId()},
        "APP_NAME", std::vector<std::string>{authRecord->GetAppName()},
        "UIABILITY_IDENTITY", std::vector<int32_t>{authRecord->GetAppIndex()},
        "MODULE_NAME", std::vector<std::string>{""},
        "FUNC_NAME", std::vector<std::string>{""},
        "ERR_CODE", std::vector<int32_t>{-1},
        "ERR_MSG", std::vector<std::string>{"Request user authorization for using special type continuous tasks"});
}
}  // namespace BackgroundTaskMgr
}  // namespace OHOS
