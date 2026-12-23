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

#ifndef FOUNDATION_RESOURCESCHEDULE_BACKGROUND_TASK_MGR_SERVICES_CONTINUOUS_TASK_INCLUDE_BG_CONTINUOUS_TASK_MGR_H
#define FOUNDATION_RESOURCESCHEDULE_BACKGROUND_TASK_MGR_SERVICES_CONTINUOUS_TASK_INCLUDE_BG_CONTINUOUS_TASK_MGR_H

#include <memory>
#include <mutex>

#include "ipc_skeleton.h"
#include "iremote_object.h"
#include "resource_manager.h"
#include "singleton.h"

#include "bgtaskmgr_inner_errors.h"
#include "bundle_info.h"
#include "continuous_task_callback_info.h"
#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
#include "task_notification_subscriber.h"
#endif
#include "continuous_task_info.h"
#include "background_task_mode.h"
#include "background_common.h"
#include "continuous_task_param.h"
#include "continuous_task_record.h"
#include "continuous_task_request.h"
#include "background_task_submode.h"
#include "ibackground_task_subscriber.h"
#include "remote_death_recipient.h"
#include "system_event_observer.h"
#include "want.h"
#include "banner_notification_record.h"
#include "iexpired_callback.h"
#include "background_task_state_info.h"
#include "dialog_event_observer.h"
#include "banner_notification_event_observer.h"
#include "data_transfer_progress.h"

namespace OHOS {
namespace BackgroundTaskMgr {
namespace {
    static constexpr uint32_t SA_ID_VOIP_CALL_MANAGER = 65968;
    static constexpr uint32_t SA_ID_HEALTH_SPORT = 9527;
    static constexpr uint32_t SA_ID_AAM_CONN = 65952;
    static constexpr uint32_t SA_ID_GAME_SERVICE = 66006;
#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
    static constexpr int32_t CANCEL_REASON_DELETE = Notification::NotificationConstant::CANCEL_REASON_DELETE;
#else
    static constexpr int32_t CANCEL_REASON_DELETE = 2;
#endif
}
class BackgroundTaskMgrService;
class DataStorageHelper;
class AuthExpiredCallbackDeathRecipient;

enum class ContinuousTaskEventTriggerType: uint32_t {
    TASK_START,
    TASK_UPDATE,
    TASK_CANCEL,
    TASK_SUSPEND,
    TASK_ACTIVE,
};

struct CachedBundleInfo {
    std::unordered_map<std::string, uint32_t> abilityBgMode_ {};
    std::string appName_ {""};
};

struct SubscriberInfo {
    SubscriberInfo(sptr<IBackgroundTaskSubscriber> subscriber, int uid, int pid, bool isHap, uint32_t flag)
        : subscriber_(subscriber), uid_(uid), pid_(pid), isHap_(isHap), flag_(flag) {};
    sptr<IBackgroundTaskSubscriber> subscriber_;
    int uid_;
    int pid_;
    bool isHap_ {false};
    uint32_t flag_ {0};
};

struct InnerApiReqBgRunningConfig {
    bool needNotification_;
    uint32_t bgModeId_;

    InnerApiReqBgRunningConfig(uint32_t bgModeId, bool needNotification)
        : needNotification_(needNotification), bgModeId_(bgModeId) {}
};

class BgContinuousTaskMgr : public DelayedSingleton<BgContinuousTaskMgr>,
                            public std::enable_shared_from_this<BgContinuousTaskMgr> {
public:
    ErrCode StartBackgroundRunning(const sptr<ContinuousTaskParam> &taskParam);
    ErrCode StartContinuousTask(const sptr<ContinuousTaskParam> &taskParam);
    ErrCode UpdateBackgroundRunning(const sptr<ContinuousTaskParam> &taskParam);
    ErrCode StopBackgroundRunning(const std::string &abilityName, int32_t abilityId, int32_t continuousTaskId = -1);
    ErrCode GetAllContinuousTasks(std::vector<std::shared_ptr<ContinuousTaskInfo>> &list);
    ErrCode GetAllContinuousTasksBySystem(std::vector<std::shared_ptr<ContinuousTaskInfo>> &list);
    ErrCode GetAllContinuousTasks(std::vector<std::shared_ptr<ContinuousTaskInfo>> &list, bool includeSuspended);
    ErrCode RequestBackgroundRunningForInner(const sptr<ContinuousTaskParamForInner> &taskParam);
    ErrCode RequestGetContinuousTasksByUidForInner(int32_t uid,
        std::vector<std::shared_ptr<ContinuousTaskInfo>> &list);
    ErrCode UpdateDataTransferProgress(const sptr<DataTransferProgress> &progressInfo);
    ErrCode AddSubscriber(const std::shared_ptr<SubscriberInfo> subscriberInfo);
    ErrCode RemoveSubscriber(const sptr<IBackgroundTaskSubscriber> &subscriber, uint32_t flag = 0);
    ErrCode ShellDump(const std::vector<std::string> &dumpOption, std::vector<std::string> &dumpInfo);
    ErrCode GetContinuousTaskApps(std::vector<std::shared_ptr<ContinuousTaskCallbackInfo>> &list, int32_t uid = -1);
    ErrCode HasContinuousTaskByUid(int32_t uid, bool &hasTask);
    ErrCode GetAllContinuousTaskApps(std::vector<std::shared_ptr<ContinuousTaskCallbackInfo>> &list);
    ErrCode AVSessionNotifyUpdateNotification(int32_t uid, int32_t pid, bool isPublish = false);
    ErrCode DebugContinuousTaskInner(const sptr<ContinuousTaskParamForInner> &taskParam);
    ErrCode IsModeSupported(const sptr<ContinuousTaskParam> &taskParam);
    ErrCode CheckTaskkeepingPermission(const sptr<ContinuousTaskParam> &taskParam,
        uint64_t callingTokenId, const std::string &bundleName, uint64_t fullTokenId);
    ErrCode RequestAuthFromUser(const sptr<ContinuousTaskParam> &taskParam, const sptr<IExpiredCallback> &callback,
        int32_t &notificationId);
    ErrCode CheckSpecialScenarioAuth(int32_t appIndex, uint32_t &authResult,
        int32_t apiVersion = API_VERSION_CHECK_SPECIAL_USER_AUTH);
    ErrCode CheckTaskAuthResult(const std::string &bundleName, int32_t userId, int32_t appIndex);
    ErrCode EnableContinuousTaskRequest(int32_t uid, bool isEnable);
    ErrCode SetBackgroundTaskState(std::shared_ptr<BackgroundTaskStateInfo> taskParam);
    ErrCode GetBackgroundTaskState(std::shared_ptr<BackgroundTaskStateInfo> taskParam, uint32_t &authResult);
    ErrCode SendNotificationByDeteTask(const std::set<std::string> &taskKeys);
    ErrCode RemoveAuthRecord(const sptr<ContinuousTaskParam> &taskParam);
    bool StopContinuousTaskByUser(const std::string &mapKey, bool isSubNotification = false,
        int32_t deleteReason = CANCEL_REASON_DELETE);
    bool StopBannerContinuousTaskByUser(const std::string &label);
    void OnAccountsStateChanged(int32_t id);
    void OnBundleInfoChanged(const std::string &action, const std::string &bundleName, int32_t uid,
        int32_t userId, int32_t appIndex);
    void OnAbilityStateChanged(int32_t uid, const std::string &abilityName, int32_t abilityId);
    void OnAppStopped(int32_t uid);
    void OnAppStateChanged(int32_t uid, int32_t state, int32_t preloadMode);
    void OnRemoteSubscriberDied(const wptr<IRemoteObject> &object);
    bool Init(const std::shared_ptr<AppExecFwk::EventRunner>& runner);
    void InitNecessaryState();
    void InitRequiredResourceInfo();
    void Clear();
    int32_t GetBgTaskUid();
    void StopContinuousTask(int32_t uid, int32_t subReason, uint32_t taskType, const std::string &key);
    void SuspendContinuousTask(
        int32_t uid, int32_t subReason, int32_t mode, const std::string &key, bool isStandby = false);
    void SuspendContinuousAudioTask(int32_t uid);
    void ActiveContinuousTask(int32_t uid, int32_t pid, const std::string &key, bool isStandby = false);
    void OnAddSystemAbility(int32_t systemAbilityId, const std::string& deviceId);
    void OnRemoveSystemAbility(int32_t systemAbilityId, const std::string& deviceId);
    void OnBannerNotificationActionButtonClick(const int32_t buttonType, const int32_t uid,
        const std::string &label);
    void HandleAuthExpiredCallbackDeath(const wptr<IRemoteObject> &remote);
    void SetLiveViewInfo(int32_t uid, bool isLiveViewPublish, const std::string &eventName);
    bool CheckLiveViewInfo(std::shared_ptr<ContinuousTaskRecord> record);
    void CancelBgTaskNotification(int32_t uid);
    void SendNotificationByLiveViewCancel(int32_t uid);
    void SendNotificationByLiveViewCancelInner(int32_t uid);
    void CancelBgTaskNotificationInner(int32_t uid);
    ErrCode OnBackup(MessageParcel& data, MessageParcel& reply);
    ErrCode OnRestore(MessageParcel& data, MessageParcel& reply);
    void OnBundleResourcesChanged();
    void OnBundleResourcesChangedInner();
    void OnPermissionDialogButtonClickInner(int32_t authResult, int32_t bundleUid, const std::string &bundleName,
        int32_t appIndex);
    ErrCode NotifyAudioStart(const int32_t uid);
    std::shared_ptr<AppExecFwk::EventHandler> GetHandler() const;
    void HandleReportAdjustEvent(int32_t uid);

private:
    void HandleRemoveTaskByMode(uint32_t mode);
    void PostRemoveTaskByMode(uint32_t mode);
    void ClearInner();
    ErrCode StartBackgroundRunningInner(std::shared_ptr<ContinuousTaskRecord> &continuousTaskRecordPtr);
    ErrCode UpdateBackgroundRunningInner(const std::string &taskInfoMapKey,
        const sptr<ContinuousTaskParam> &taskParam);
    ErrCode UpdateTaskInfo(std::shared_ptr<ContinuousTaskRecord> record, const sptr<ContinuousTaskParam> &taskParam);
    ErrCode UpdateTaskNotification(std::shared_ptr<ContinuousTaskRecord> record,
        const sptr<ContinuousTaskParam> &taskParam);
    ErrCode UpdateBackgroundRunningByTaskIdInner(int32_t uid, const sptr<ContinuousTaskParam> &taskParam);
    ErrCode StartBackgroundRunningForInner(const sptr<ContinuousTaskParamForInner> &taskParam,
        const int32_t callingUid);
    ErrCode StopBackgroundRunningInner(int32_t uid, const std::string &abilityName, int32_t abilityId,
        int32_t continuousTaskId = -1);
    ErrCode StopBackgroundRunningForInner(const sptr<ContinuousTaskParamForInner> &taskParam, int32_t callingUid);
    ErrCode GetAllContinuousTasksInner(int32_t uid, std::vector<std::shared_ptr<ContinuousTaskInfo>> &list,
        bool includeSuspended = true, bool exemptUid = false);
    ErrCode UpdateDataTransferProgressInner(int32_t uid, const sptr<DataTransferProgress> &progressInfo);
    ErrCode CheckIsSysReadyAndPermission(int32_t callingUid);
    ErrCode AddSubscriberInner(const std::shared_ptr<SubscriberInfo> subscriberInfo);
    ErrCode RemoveSubscriberInner(const sptr<IBackgroundTaskSubscriber> &subscriber, uint32_t flag = 0);
    ErrCode ShellDumpInner(const std::vector<std::string> &dumpOption, std::vector<std::string> &dumpInfo);
    ErrCode SendContinuousTaskNotification(std::shared_ptr<ContinuousTaskRecord> &ContinuousTaskRecordPtr,
        bool isApiTrigger = false);
    ErrCode GetContinuousTaskAppsInner(std::vector<std::shared_ptr<ContinuousTaskCallbackInfo>> &list, int32_t uid,
        bool includeSuspended = false);
    ErrCode CheckAvsessionSendNotification(int32_t uid, bool isPublish);
    ErrCode AVSessionNotifyUpdateNotificationInner(int32_t uid, int32_t pid, bool isPublish = false);
    void ReportAvSessionNotificationState(int32_t uid, bool isPublish);
    ErrCode RefreshNotificationByAvSession(int32_t uid);
    void RemoveAudioPlaybackDelayTask(int32_t uid);
    ErrCode StopBackgroundRunningByContext(int32_t uid, const std::string &abilityName, int32_t abilityId);
    ErrCode StopBackgroundRunningByTask(const std::shared_ptr<ContinuousTaskRecord> &task);
    void HandlePersistenceData();
    void HandleOnExtensionRestore();
    void RestoreApplyRecord();
    void RecoverRenderPid(std::shared_ptr<ContinuousTaskRecord> record);
    void CheckPersistenceData(const std::vector<AppExecFwk::RunningProcessInfo> &allProcesses);
    void DumpAllTaskInfo(std::vector<std::string> &dumpInfo);
    void DumpCancelTask(const std::vector<std::string> &dumpOption, bool cleanAll);
    void DumpAuthRecordInfo(std::unordered_map<std::string, std::shared_ptr<BannerNotificationRecord>>& allRecord);
    bool AddAppNameInfos(const AppExecFwk::BundleInfo &bundleInfo, CachedBundleInfo &cachedBundleInfo);
    bool CheckProcessUidInfo(const std::vector<AppExecFwk::RunningProcessInfo> &allProcesses, int32_t uid);
    uint32_t GetBackgroundModeInfo(int32_t uid, const std::string &abilityName);
    bool AddAbilityBgModeInfos(const AppExecFwk::BundleInfo &bundleInfo, CachedBundleInfo &cachedBundleInfo,
        const std::shared_ptr<ContinuousTaskRecord> &record);
    bool RegisterNotificationSubscriber();
    bool RegisterSysCommEventListener();
    bool RegisterDialogClickListener();
    bool RegisterBannerNotificationClickListener();
    bool GetNotificationPrompt();
    bool GetNotificationTextForMode(std::shared_ptr<Global::Resource::ResourceManager> &resourceManager);
    void FilterNotificationMode(const std::shared_ptr<ContinuousTaskRecord> record, std::vector<uint32_t> &checkModes);
    ErrCode MergeNotificationText(std::string &notificationText, const std::vector<uint32_t> &checkModes,
        const std::string &mergeBlueNotificationText);
    ErrCode FormatNotificationText(std::string &notificationText, const std::vector<uint32_t> &checkModes,
        const std::string &mergeBlueNotificationText,
        std::vector<std::tuple<Global::Resource::ResourceManager::NapiValueType, std::string>> &jsParams);
    ErrCode SingleModeNotificationText(std::string &notificationText, const std::vector<uint32_t> &checkModes,
        const std::string &mergeBlueNotificationText, const std::shared_ptr<ContinuousTaskRecord> record);
    bool FormatBannerNotificationContext(const std::string &appName, std::string &bannerContent);
    bool SetCachedBundleInfo(const std::shared_ptr<ContinuousTaskRecord> &record);
    void HandleStopContinuousTask(int32_t uid, int32_t subReason, uint32_t taskType, const std::string &key);
    void HandleSuspendContinuousTask(int32_t uid, int32_t subReason, int32_t mode, const std::string &key);
    void HandleSuspendContinuousAudioTask(int32_t uid);
    void HandleActiveContinuousTask(int32_t uid, int32_t pid, const std::string &key);
    void HandleActiveNotification(std::shared_ptr<ContinuousTaskRecord> record);
    void RecoveryNotification(std::shared_ptr<ContinuousTaskRecord> &record, std::string &notificationLabel,
        int32_t &notificationId, std::vector<int32_t> &notificationOldIds);
    void OnRemoteSubscriberDiedInner(const wptr<IRemoteObject> &object);
    void OnContinuousTaskChanged(const std::shared_ptr<ContinuousTaskRecord> continuousTaskInfo,
        ContinuousTaskEventTriggerType changeEventType);
    ErrCode CheckBgmodeType(uint32_t configuredBgMode, uint32_t requestedBgModeId, bool isNewApi,
        const std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord);
    ErrCode CheckBgmodeTypeNewApi(uint32_t configuredBgMode, uint32_t requestedBgModeId,
        const std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord);
    bool AllowUseTaskKeeping(const std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord);
    bool CheckSpecialScenarioACLPermission(uint64_t callingTokenId);
    ErrCode AllowUseSpecial(const std::shared_ptr<ContinuousTaskRecord> record);
    ErrCode CheckBgmodeTypeForInner(uint32_t requestedBgModeId);
    void InitRecordParam(std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord,
        const sptr<ContinuousTaskParam> &taskParam, int32_t userId);
    std::shared_ptr<AAFwk::Want> ParseWantAgent(const sptr<ContinuousTaskParam> &taskParam,
        std::shared_ptr<ContinuousTaskRecord> &continuousTaskRecord);
    ErrCode CheckSubMode(const std::shared_ptr<AAFwk::Want> want, std::shared_ptr<ContinuousTaskRecord> record);
    ErrCode CheckNotificationText(std::string &notificationText,
        const std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord, bool skipLiveViewCheck = false);
    ErrCode CheckSpecialNotificationText(std::string &notificationText,
        const std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord, uint32_t mode);
    int32_t RefreshTaskRecord();
    void HandleAppContinuousTaskStop(int32_t uid);
    bool checkPidCondition(const std::vector<AppExecFwk::RunningProcessInfo> &allProcesses, int32_t pid);
    bool checkNotificationCondition(const std::set<std::string> &notificationLabels, const std::string &label);
    std::shared_ptr<Global::Resource::ResourceManager> GetBundleResMgr(const AppExecFwk::BundleInfo &bundleInfo);
    std::string GetMainAbilityLabel(const std::string &bundleName, int32_t userId);
    std::string GetNotificationText(const std::shared_ptr<ContinuousTaskRecord> record);
    void RemoveContinuousTaskRecordByUidAndMode(int32_t uid, uint32_t mode);
    void RemoveContinuousTaskRecordByUid(int32_t uid);
    void ReclaimProcessMemory(int32_t pid);
    void SetReason(const std::string &mapKey, int32_t reason, int32_t detailedCancelReason = 0);
    uint32_t GetModeNumByTypeIds(const std::vector<uint32_t> &typeIds);
    void NotifySubscribers(ContinuousTaskEventTriggerType changeEventType,
        const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo);
    void NotifySubscribersTaskStart(const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo);
    void NotifySubscribersTaskUpdate(const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo);
    void NotifySubscribersTaskCancel(const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo);
    void NotifySubscribersTaskSuspend(const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo);
    void NotifySubscribersTaskActive(const std::shared_ptr<ContinuousTaskCallbackInfo> &continuousTaskCallbackInfo);
    void ReportHisysEvent(ContinuousTaskEventTriggerType changeEventType,
        const std::shared_ptr<ContinuousTaskRecord> &continuousTaskInfo);
    void ReportHisysEventTaskUpdate(const std::shared_ptr<ContinuousTaskRecord> &continuousTaskInfo);
    bool CanNotifyHap(const std::shared_ptr<SubscriberInfo> subscriberInfo,
        const std::shared_ptr<ContinuousTaskCallbackInfo> &callbackInfo);
    bool IsExistCallback(int32_t uid, uint32_t type);
    ErrCode CheckCombinedTaskNotification(std::shared_ptr<ContinuousTaskRecord> &record, bool &sendNotification);
    bool StopContinuousTaskByUserInner(const std::string &key, bool isSubNotification);
    bool StopBannerContinuousTaskByUserInner(const std::string &label);
    ErrCode DetermineMatchCombinedTaskNotifacation(std::shared_ptr<ContinuousTaskRecord> recordParam,
        bool &sendNotification);
    ErrCode StartBackgroundRunningSubmit(std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord,
        std::string &taskInfoMapKey);
    ErrCode CheckAbilityTaskNum(const std::shared_ptr<ContinuousTaskRecord> record);
    bool CheckRenderPids(int32_t uid, const std::vector<uint32_t> &renderPids);
    bool CheckPermissionForInner(const sptr<ContinuousTaskParamForInner> &taskParam, int32_t callingUid);
    ErrCode AllowApplyContinuousTaskByRequestObject(const std::shared_ptr<ContinuousTaskRecord> record);
    ErrCode AllowApplyContinuousTask(const std::shared_ptr<ContinuousTaskRecord> record);
    ErrCode SendLiveViewAndOtherNotification(std::shared_ptr<ContinuousTaskRecord> record,
        bool isSendSub = false);
    std::shared_ptr<ContinuousTaskRecord> CreateSubRecordForLiveView(
        const std::shared_ptr<ContinuousTaskRecord> &record);
    ErrCode SendNotification(const std::shared_ptr<ContinuousTaskRecord> subRecord,
        std::shared_ptr<ContinuousTaskRecord> record, const std::string &appName, bool isSubNotification);
    ErrCode CheckAuthParam(std::shared_ptr<ContinuousTaskRecord> record, const sptr<IExpiredCallback>& callback,
        int32_t apiVersion);
    ErrCode RequestAuthFromUserInner(std::shared_ptr<ContinuousTaskRecord> record,
        const sptr<IExpiredCallback> &callback, int32_t &notification, int32_t apiVersion);
    ErrCode CheckSpecialScenarioAuthInner(uint32_t &authResult, const std::string &bundleName,
        int32_t userId, int32_t appIndex, int32_t apiVersion);
    ErrCode CheckModeSupportedPermission(const sptr<ContinuousTaskParam> &taskParam);
    ErrCode CheckSpecialModePermission(const sptr<ContinuousTaskParam> &taskParam);
    void HandleAuthExpiredCallbackDeathInner(const wptr<IRemoteObject> &remote);
    ErrCode RefreshAuthRecord();
    ErrCode CheckTaskAuthResultInner(const std::string &bundleName, int32_t userId, int32_t appIndex);
    ErrCode SetBackgroundTaskStateInner(std::shared_ptr<BackgroundTaskStateInfo> taskParam);
    ErrCode GetBackgroundTaskStateInner(std::shared_ptr<BackgroundTaskStateInfo> taskParam, uint32_t &authResult);
    void NotifySubscriberAudioTaskStop(const std::shared_ptr<ContinuousTaskRecord> record);
    void NotifySubscriberAudioTaskStart(const std::shared_ptr<ContinuousTaskRecord> record);
    std::shared_ptr<ContinuousTaskCallbackInfo> MakeCallbackInfo(const std::shared_ptr<ContinuousTaskRecord> record);
    bool CheckApplySpecial(const std::string &bundleName, int32_t &userId, bool checkPermission = true);
    ErrCode SendNotificationByDeteTaskInner(const std::set<std::string> &taskKeys);
    void SendNotificationByDeteTaskDelay(const std::string &taskKey, int32_t uid);
    std::string GetAudioNotifyTaskName(int32_t uid);
    void ReportXpowerHisysevent(
        const std::string &type, const std::shared_ptr<ContinuousTaskRecord> &continuousTaskRecord, int32_t ret);
    void ClearBgOsAccountTask(const std::vector<int32_t> &activatedOsAccountIds);
    ErrCode CancelNotification(const std::shared_ptr<ContinuousTaskRecord> continuousTaskInfo);
    void HandleSuspendContinuousTaskByStandby(int32_t uid, int32_t pid, int32_t mode, const std::string &key);
    void HandleActiveContinuousTaskByStandby(int32_t uid, int32_t pid, const std::string &key);
    std::string GetAbilityNamePid(const sptr<ContinuousTaskParamForInner> &taskParam, int32_t pid, int32_t callingUid);
    void GetLiveViewAndMediaControllerByUid(int32_t uid, bool &liveViewState, bool &mediaControllerState);
    bool CheckPublishTaskNotification(const std::shared_ptr<ContinuousTaskRecord> record);
    void ReportTaskAdjustEventByTask(const std::shared_ptr<ContinuousTaskRecord> record,
        ContinuousTaskEventTriggerType changeEventType);
    bool CheckReportTaskAdjustEvent(int32_t uid);
    void ReportTaskAdjustEventByUid(int32_t uid);
    void ReportTaskAdjustEvent(const std::map<pid_t, std::set<uint32_t>> &pidModeMap, nlohmann::json &payload);
    bool CheckOnlyNavigationOnlyLiveView(std::shared_ptr<ContinuousTaskRecord> record);
    bool CheckOnlyProgressLiveView(std::shared_ptr<ContinuousTaskRecord> record);
    bool CheckNavigationAndProgressLiveView(std::shared_ptr<ContinuousTaskRecord> record);
    ErrCode CheckUpdateTypeNotAllowed(int32_t uid, const std::vector<uint32_t> &oldModes,
        const std::vector<uint32_t> &newModes);
    ErrCode UpdateNotificationByTask(const std::vector<uint32_t> &oldModes, const std::vector<uint32_t> &oldSubModes,
        std::shared_ptr<ContinuousTaskRecord> record);
    ErrCode UpdateNotificationForNoDtMode(const std::vector<uint32_t> &oldModes,
        const std::vector<uint32_t> &oldSubModes, std::shared_ptr<ContinuousTaskRecord> record,
        const std::vector<uint32_t> &newModes);
    ErrCode UpdateNotificationForNewHaveDtMode(const std::vector<uint32_t> &oldModes,
        std::shared_ptr<ContinuousTaskRecord> record, const std::vector<uint32_t> &newModes,
        const std::vector<uint32_t> &newSubModes);
    ErrCode UpdateNotificationForOldHaveDtMode(const std::vector<uint32_t> &oldModes,
        std::shared_ptr<ContinuousTaskRecord> record);
    ErrCode UpdateNotificationForAllDtMode(const std::vector<uint32_t> &oldModes,
        std::shared_ptr<ContinuousTaskRecord> record, const std::vector<uint32_t> &newModes,
        const std::vector<uint32_t> &newSubModes);
    void ResendNotificationByAnsRestartInner();
    void SendAvsessionNotification(std::shared_ptr<ContinuousTaskRecord> record);
    void InitAvsessionNotification(std::shared_ptr<ContinuousTaskRecord> record);
    void OnBackSendAvsessionNotification(int32_t uid);

#ifdef HAS_OS_ACCOUNT_CAR
    void ClearBgOsAccountTaskInCar();
#endif
    ErrCode RemoveAuthRecordInner(const std::shared_ptr<ContinuousTaskRecord> record);
    void InitNotificationText();
    void NotifyAudioStartInner(const int32_t uid);
    bool InitSubNotificationRecord(const std::shared_ptr<ContinuousTaskRecord> record,
        std::shared_ptr<ContinuousTaskRecord> subRecord);
    void OnBannerNotificationActionButtonClickInner(const int32_t buttonType,
        const int32_t uid, const std::string &label);
    void HisysEventRequestAuth(const std::shared_ptr<BannerNotificationRecord> authRecord);
private:
    std::atomic<bool> isSysReady_ {false};
    int32_t bgTaskUid_ {-1};
    std::shared_ptr<AppExecFwk::EventHandler> handler_ {nullptr};
    std::unordered_map<std::string, std::shared_ptr<ContinuousTaskRecord>> continuousTaskInfosMap_ {};
    std::unordered_map<int32_t, bool> avSessionNotification_ {};
    std::unordered_map<int32_t, bool> reportedAvSessionNotification_ {};
    std::mutex delayTasksMutex_;
    std::unordered_set<int32_t> delayTasks_;
    std::mutex liveViewInfoMutex_;
    std::unordered_map<int32_t, std::unordered_set<std::string>> liveViewInfo_ {};

#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
    std::shared_ptr<TaskNotificationSubscriber> subscriber_ {nullptr};
#endif
    std::shared_ptr<SystemEventObserver> systemEventListener_ {nullptr};
    std::shared_ptr<DialogEventObserver> dialogClickListener_ {nullptr};
    std::shared_ptr<BannerNotificationEventObserver> bannerNotificationClickListener_ {nullptr};
    std::list<std::shared_ptr<SubscriberInfo>> bgTaskSubscribers_ {};
    sptr<RemoteDeathRecipient> susriberDeathRecipient_ {nullptr};
    std::unordered_map<int32_t, CachedBundleInfo> cachedBundleInfos_ {};
    std::unordered_map<int32_t, std::vector<uint32_t>> applyTaskOnForeground_ {};
    std::unordered_map<std::string, std::shared_ptr<BannerNotificationRecord>> bannerNotificationRecord_ {};
    std::set<int32_t> appOnForeground_ {};
    std::vector<std::string> continuousTaskText_ {};
    std::vector<std::string> continuousTaskSubText_ {};
    std::vector<std::string> startingTaskText_ {};
    std::vector<std::string> bannerNotificationBtn_ {};
    sptr<AuthExpiredCallbackDeathRecipient> authCallbackDeathRecipient_ {nullptr};
    std::map<std::string, sptr<IExpiredCallback>> expiredCallbackMap_;
    int32_t continuousTaskIdIndex_ = 0;
    std::unordered_set<int32_t> disableRequestUidList_ {};
    std::map<uint32_t, std::pair<std::string, std::string>> modeForNotificationText_ {};

    DECLARE_DELAYED_SINGLETON(BgContinuousTaskMgr);
};

class AuthExpiredCallbackDeathRecipient final : public IRemoteObject::DeathRecipient {
public:
    explicit AuthExpiredCallbackDeathRecipient(const wptr<BackgroundTaskMgrService> &service);
    ~AuthExpiredCallbackDeathRecipient() override;
    DISALLOW_COPY_AND_MOVE(AuthExpiredCallbackDeathRecipient);
    void OnRemoteDied(const wptr<IRemoteObject> &remote) override;

private:
    wptr<BackgroundTaskMgrService> service_;
};
}  // namespace BackgroundTaskMgr
}  // namespace OHOS
#endif  // FOUNDATION_RESOURCESCHEDULE_BACKGROUND_TASK_MGR_SERVICES_CONTINUOUS_TASK_INCLUDE_BG_CONTINUOUS_TASK_MGR_H