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

#include <functional>
#include <chrono>
#include <thread>

#include "gtest/gtest.h"
#include "bgtask_common.h"
#include "background_mode.h"
#include "background_task_subscriber_proxy.h"
#include "bgtaskmgr_inner_errors.h"
#include "background_task_subscriber.h"
#include "bg_continuous_task_dumper.h"
#include "bg_continuous_task_mgr.h"
#include "common_event_support.h"
#include "want_agent.h"
#include "user_auth_result.h"
#include "common_utils.h"
#include "expired_callback_proxy.h"
#include "expired_callback_stub.h"
#include "running_process_info.h"
#include "background_task_observer.h"
#include "progress_info.h"
#include "data_transfer_progress.h"
#ifdef GAME_PRE_LAUNCH_ENABLE
#include "game_pre_launch_mgr.h"
#endif

using namespace testing::ext;

namespace OHOS {
namespace BackgroundTaskMgr {
namespace {
static constexpr int32_t SLEEP_TIME = 500;
static constexpr int32_t PROMPT_NUMS = 10;
static constexpr uint32_t LOCATION_BGMODE = 8;
static constexpr uint32_t BLUETOOTH_INTERACTION = 16;
static constexpr uint32_t BGMODE_WIFI_INTERACTION = 64;
static constexpr uint32_t PC_BGMODE_TASK_KEEPING = 256;
static constexpr uint32_t BGMODE_MODE_AV_PLAYBACK_AND_RECORD = 2048;
static constexpr uint32_t BGMODE_SPECIAL_SCENARIO_PROCESSING = 4096;
static constexpr uint32_t BGMODE_AUDIO_PLAYBACK_ID = 2;
static constexpr uint32_t BGMODE_AUDIO_RECORDING_ID = 3;
static constexpr uint32_t LOCATION_BGMODE_ID = 4;
static constexpr uint32_t BGMODE_WIFI_INTERACTION_ID = 7;
static constexpr uint32_t BGMODE_VOIP_ID = 8;
static constexpr uint32_t BGMODE_TASK_KEEPING_ID = 9;
static constexpr uint32_t BGMODE_WORKOUT_ID = 10;
static constexpr uint32_t BGMODE_SPECIAL_SCENARIO_PROCESSING_ID = 13;
static constexpr uint32_t INVALID_BGMODE_ID = 14;
static constexpr int32_t DEFAULT_USERID = 100;
static constexpr int32_t TEST_NUM_ONE = 1;
static constexpr int32_t TEST_NUM_TWO = 2;
static constexpr int32_t TEST_NUM_THREE = 3;
static constexpr uint32_t CALL_KIT_SA_UID = 7022;
#ifdef FEATURE_PRODUCT_WATCH
static constexpr uint32_t HEALTHSPORT_SA_UID = 7500;
#else
static constexpr uint32_t HEALTHSPORT_SA_UID = 7259;
#endif
static constexpr uint32_t CONFIGURE_ALL_MODES = 0x1FF;
static constexpr char BG_TASK_SUB_MODE_TYPE[] = "subMode";
static constexpr char SEPARATOR[] = "_";
}
class BgContinuousTaskMgrTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();
    inline void SleepForFC()
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(SLEEP_TIME));
    }

    static std::shared_ptr<BgContinuousTaskMgr> bgContinuousTaskMgr_;
};

std::shared_ptr<BgContinuousTaskMgr> BgContinuousTaskMgrTest::bgContinuousTaskMgr_ = nullptr;

void BgContinuousTaskMgrTest::SetUpTestCase()
{
    bgContinuousTaskMgr_ = BgContinuousTaskMgr::GetInstance();
    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskText_), PROMPT_NUMS, "bgmode_test");
    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskSubText_), PROMPT_NUMS, "bgmsubmode_test");
    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->startingTaskText_), PROMPT_NUMS, "starttask_test");
    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->bannerNotificationBtn_), PROMPT_NUMS,
        "bannernotification_test");
    bgContinuousTaskMgr_->isSysReady_.store(true);
    std::shared_ptr<AppExecFwk::EventRunner> runner = AppExecFwk::EventRunner::Create("tdd_test_handler");
    bgContinuousTaskMgr_->handler_ = std::make_shared<AppExecFwk::EventHandler>(runner);
    bgContinuousTaskMgr_->modeForNotificationText_.clear();
    bgContinuousTaskMgr_->InitNotificationText();
    for (auto &iter : bgContinuousTaskMgr_->modeForNotificationText_) {
        iter.second.second = "bgmode_test";
    }
}

void BgContinuousTaskMgrTest::TearDownTestCase() {}

void BgContinuousTaskMgrTest::SetUp() {}

void BgContinuousTaskMgrTest::TearDown()
{
    std::vector<string> dumpOption;
    dumpOption.emplace_back("-C");
    dumpOption.emplace_back("--cancel_all");
    std::vector<string> dumpInfo;
    bgContinuousTaskMgr_->ShellDump(dumpOption, dumpInfo);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
}

class TestBackgroundTaskSubscriber : public BackgroundTaskSubscriber {
public:
    void OnContinuousTaskStart(const std::shared_ptr<ContinuousTaskCallbackInfo>
        &continuousTaskCallbackInfo) override {}

    void OnContinuousTaskStop(const std::shared_ptr<ContinuousTaskCallbackInfo>
        &continuousTaskCallbackInfo) override {}
};

class TestExpiredCallbackStub : public ExpiredCallbackStub {
public:
    ErrCode OnExpired() override {return ERR_OK;}
    ErrCode OnExpiredAuth(int32_t authResult) override {return ERR_OK;}
};

// 创建测试用的 ContinuousTaskRecord
std::shared_ptr<ContinuousTaskRecord> CreateTestTaskRecord(
    int32_t uid, const std::string &bundleName, const std::string &abilityName, uint32_t bgModeId)
{
    auto record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    record->bundleName_ = bundleName;
    record->abilityName_ = abilityName;
    record->abilityId_ = 0;
    record->bgModeIds_.push_back(bgModeId);
    record->isFromWebview_ = false;
    return record;
}

/**
 * @tc.name: StartBackgroundRunning_001
 * @tc.desc: start background runnging use new api test.
 * @tc.type: FUNC
 * @tc.require: SR000GGT7U AR000GH6ER AR000GH6EM AR000GH6EN AR000GH6EO
 */
HWTEST_F(BgContinuousTaskMgrTest, StartBackgroundRunning_001, TestSize.Level1)
{
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(nullptr), (int32_t)ERR_BGTASK_CHECK_TASK_PARAM);
    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam();
    EXPECT_NE(taskParam, nullptr);
    taskParam->appName_ = "Entry";
    taskParam->isNewApi_ = true;
    taskParam->abilityId_ = 1;
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_BGTASK_CHECK_TASK_PARAM);
    taskParam->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_BGTASK_CHECK_TASK_PARAM);
    taskParam->abilityName_ = "";
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_BGTASK_CHECK_TASK_PARAM);
    taskParam->abilityName_ = "ability1";
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_BGTASK_INVALID_BGMODE);
    taskParam->bgModeId_ = 9;
    taskParam->bgModeIds_.clear();
    EXPECT_NE((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), -1);
    taskParam->bgModeId_ = 1;
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_BGTASK_INVALID_BGMODE);
    taskParam->bgModeId_ = 4;
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_OK);
}

/**
 * @tc.name: StartBackgroundRunning_002
 * @tc.desc: start background runnging use old api test.
 * @tc.type: FUNC
 * @tc.require: SR000GGT7T AR000GH6ER AR000GH6EP AR000GJ9PR AR000GH6G8
 */
HWTEST_F(BgContinuousTaskMgrTest, StartBackgroundRunning_002, TestSize.Level1)
{
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(nullptr), (int32_t)ERR_BGTASK_CHECK_TASK_PARAM);
    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam();
    EXPECT_NE(taskParam, nullptr);
    taskParam->appName_ = "Entry";
    taskParam->isNewApi_ = false;
    taskParam->bgModeId_ = 0;
    taskParam->abilityName_ = "";
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_BGTASK_CHECK_TASK_PARAM);
    taskParam->abilityName_ = "ability1";
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_OK);
}

/**
 * @tc.name: StartBackgroundRunning_003
 * @tc.desc: start background runnging by abilityIds test.
 * @tc.type: FUNC
 * @tc.require: issueI99HSB
 */
HWTEST_F(BgContinuousTaskMgrTest, StartBackgroundRunning_003, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    int taskSize = 0;
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    // start one task by abilityId is 1
    sptr<ContinuousTaskParam> taskParam1 = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {1, 2, 3}, 1);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam1), (int32_t)ERR_OK);

    taskSize = bgContinuousTaskMgr_->continuousTaskInfosMap_.size();
    EXPECT_EQ(taskSize, 1);

    int32_t abilityId = -1;
    std::unordered_map<std::string, std::shared_ptr<ContinuousTaskRecord>>::iterator iter;
    for (iter = bgContinuousTaskMgr_->continuousTaskInfosMap_.begin();
        iter != bgContinuousTaskMgr_->continuousTaskInfosMap_.end(); ++iter) {
        abilityId = iter->second->GetAbilityId();
    }
    EXPECT_EQ(abilityId, 1);

    // start one task by abilityId is 2
    sptr<ContinuousTaskParam> taskParam2 = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {1, 2, 3}, 2);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam2), (int32_t)ERR_OK);

    taskSize = bgContinuousTaskMgr_->continuousTaskInfosMap_.size();
    EXPECT_EQ(taskSize, 2);

    // agent start one task by abilityId is 2
    sptr<ContinuousTaskParam> taskParam3 = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {1, 2, 3}, 2);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam3),
        (int32_t)ERR_BGTASK_OBJECT_EXISTS);

    taskSize = bgContinuousTaskMgr_->continuousTaskInfosMap_.size();
    EXPECT_EQ(taskSize, 2);

    // stop one task by abilityId is 1
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StopBackgroundRunning(taskParam1->abilityName_, 1), (int32_t)ERR_OK);

    taskSize = bgContinuousTaskMgr_->continuousTaskInfosMap_.size();
    EXPECT_EQ(taskSize, 1);

    // stop one task by abilityId is 2
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StopBackgroundRunning(taskParam2->abilityName_, 2), (int32_t)ERR_OK);

    taskSize = bgContinuousTaskMgr_->continuousTaskInfosMap_.size();
    EXPECT_EQ(taskSize, 0);

    // agent stop one task by abilityId is 2
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StopBackgroundRunning(taskParam2->abilityName_, 2),
        (int32_t)ERR_BGTASK_OBJECT_NOT_EXIST);

    taskSize = bgContinuousTaskMgr_->continuousTaskInfosMap_.size();
    EXPECT_EQ(taskSize, 0);
}

/**
 * @tc.name: StartAndUpdateBackgroundRunning_001
 * @tc.desc: use batch api.
 * @tc.type: FUNC
 * @tc.require: issueI94UH9 issueI99HSB
 */
HWTEST_F(BgContinuousTaskMgrTest, StartAndUpdateBackgroundRunning_001, TestSize.Level1)
{
    // 1 modes is empty
    sptr<ContinuousTaskParam> taskParam1 = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {});
    EXPECT_NE(taskParam1, nullptr);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam1), (int32_t)ERR_BGTASK_CHECK_TASK_PARAM);

    // 2 set configure mode is CONFIGURE_ALL_MODES
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    EXPECT_EQ(bgContinuousTaskMgr_->GetBackgroundModeInfo(1, "abilityName"), 0u);
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    // 3 start ok
    sptr<ContinuousTaskParam> taskParam2 = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {1, 2, 3}, 1);
    EXPECT_NE(taskParam2, nullptr);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam2), (int32_t)ERR_OK);

    // 4 update ok
    sptr<ContinuousTaskParam> taskParam3 = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {4}, 1);
    EXPECT_NE(taskParam3, nullptr);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->UpdateBackgroundRunning(taskParam3), (int32_t)ERR_OK);

    // 5 update invalid
    sptr<ContinuousTaskParam> taskParam4 = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {10}, 1);
    EXPECT_NE(taskParam4, nullptr);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->UpdateBackgroundRunning(taskParam4), (int32_t)ERR_BGTASK_INVALID_BGMODE);

    // 6 stop ok
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StopBackgroundRunning(taskParam2->abilityName_, 1), (int32_t)ERR_OK);

    // 7 no start then update error
    sptr<ContinuousTaskParam> taskParam5 = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {1, 2});
    EXPECT_NE(taskParam5, nullptr);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->UpdateBackgroundRunning(taskParam5), (int32_t)ERR_BGTASK_OBJECT_NOT_EXIST);
}

/**
 * @tc.name: StopBackgroundRunning_001
 * @tc.desc: stop background runnging test.
 * @tc.type: FUNC
 * @tc.require: SR000GGT7V AR000GH6ES AR000GH6EM AR000GH6G9 AR000GH56K issueI99HSB
 */
HWTEST_F(BgContinuousTaskMgrTest, StopBackgroundRunning_001, TestSize.Level1)
{
    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam();
    EXPECT_NE(taskParam, nullptr);
    taskParam->isNewApi_ = true;
    taskParam->appName_ = "Entry";
    taskParam->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    taskParam->abilityName_ = "ability1";
    taskParam->bgModeId_ = 4;
    taskParam->abilityId_ = 1;
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StopBackgroundRunning("", 1), (int32_t)ERR_BGTASK_INVALID_PARAM);
    SleepForFC();
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StopBackgroundRunning("ability1", 1),
        (int32_t)ERR_BGTASK_OBJECT_NOT_EXIST);
    SleepForFC();
    bgContinuousTaskMgr_->StartBackgroundRunning(taskParam);
    SleepForFC();
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StopBackgroundRunning("ability1", 1), (int32_t)ERR_OK);
}

/**
 * @tc.name: StopBackgroundRunning_002
 * @tc.desc: stop background runnging test.
 * @tc.type: FUNC
 * @tc.require: issues#I8FWJH issueI99HSB
 */
HWTEST_F(BgContinuousTaskMgrTest, StopBackgroundRunning_002, TestSize.Level1)
{
    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam();
    EXPECT_NE(taskParam, nullptr);
    taskParam->isNewApi_ = true;
    taskParam->appName_ = "Entry";
    taskParam->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    taskParam->abilityName_ = "ability1";
    taskParam->bgModeId_ = 2;
    taskParam->abilityId_ = 1;
    bgContinuousTaskMgr_->StartBackgroundRunning(taskParam);
    SleepForFC();
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StopBackgroundRunning("ability1", 1), (int32_t)ERR_OK);
}

/**
 * @tc.name: SubscribeContinuousTask_001
 * @tc.desc: subscribe continuous task event callback test.
 * @tc.type: FUNC
 * @tc.require: SR000GGT81 AR000GH6EM AR000GH6G9 AR000GH6ET
 */
HWTEST_F(BgContinuousTaskMgrTest, SubscribeContinuousTask_001, TestSize.Level1)
{
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->AddSubscriber(nullptr), (int32_t)ERR_BGTASK_INVALID_PARAM);
    SleepForFC();
    auto subscriber = new (std::nothrow) TestBackgroundTaskSubscriber();
    EXPECT_NE(subscriber, nullptr);
    auto info = std::make_shared<SubscriberInfo>(subscriber->GetImpl(), 1, 1, 0, 0);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->AddSubscriber(info), (int32_t)ERR_OK);
}

/**
 * @tc.name: UnsubscribeContinuousTask_001
 * @tc.desc: unsubscribe continuous task event callback test.
 * @tc.type: FUNC
 * @tc.require: SR000GGT7U AR000GH6EM AR000GH6G9 AR000GH6ET
 */
HWTEST_F(BgContinuousTaskMgrTest, UnsubscribeContinuousTask_001, TestSize.Level1)
{
    auto subscriber = new (std::nothrow) TestBackgroundTaskSubscriber();
    EXPECT_NE(subscriber, nullptr);
    auto info = std::make_shared<SubscriberInfo>(subscriber->GetImpl(), 1, 1, 0, 0);
    bgContinuousTaskMgr_->AddSubscriber(info);
    SleepForFC();
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->RemoveSubscriber(subscriber->GetImpl()), (int32_t)ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_002
 * @tc.desc: test SetCachedBundleInfo.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = 1;
    continuousTaskRecord->userId_ = 1;
    continuousTaskRecord->bundleName_ = "false-test";
    EXPECT_FALSE(bgContinuousTaskMgr_->SetCachedBundleInfo(continuousTaskRecord));
    continuousTaskRecord->bundleName_ = "empty-info";
    EXPECT_FALSE(bgContinuousTaskMgr_->SetCachedBundleInfo(continuousTaskRecord));
    continuousTaskRecord->bundleName_ = "valid";
    EXPECT_TRUE(bgContinuousTaskMgr_->SetCachedBundleInfo(continuousTaskRecord));
}

/**
 * @tc.name: BgTaskManagerUnitTest_003
 * @tc.desc: test CheckBgmodeType.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_003, TestSize.Level1)
{
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->bundleName_ = "bundleName";
    continuousTaskRecord->isNewApi_ = false;
    continuousTaskRecord->isSystem_ = true;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(0, 0, false, continuousTaskRecord), ERR_BGMODE_NULL_OR_TYPE_ERR);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(1, 1, false, continuousTaskRecord), ERR_BGMODE_NULL_OR_TYPE_ERR);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(1, 0, false, continuousTaskRecord), ERR_OK);
    continuousTaskRecord->isSystem_ = false;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(BGMODE_WIFI_INTERACTION, BGMODE_WIFI_INTERACTION_ID,
        true, continuousTaskRecord), ERR_BGTASK_NOT_SYSTEM_APP);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(BGMODE_VOIP, BGMODE_VOIP_ID, true, continuousTaskRecord), ERR_OK);
    continuousTaskRecord->isSystem_ = true;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(BGMODE_WIFI_INTERACTION, BGMODE_WIFI_INTERACTION_ID,
        true, continuousTaskRecord), ERR_OK);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(BGMODE_VOIP, BGMODE_VOIP_ID, true, continuousTaskRecord), ERR_OK);
    if (SUPPORT_TASK_KEEPING) {
        EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(PC_BGMODE_TASK_KEEPING, BGMODE_TASK_KEEPING_ID, true,
        continuousTaskRecord), ERR_OK);
    } else {
        EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(PC_BGMODE_TASK_KEEPING, BGMODE_TASK_KEEPING_ID, true,
        continuousTaskRecord), ERR_BGTASK_KEEPING_TASK_VERIFY_ERR);
    }
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(BGMODE_VOIP, BGMODE_VOIP_ID, true, continuousTaskRecord), ERR_OK);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(LOCATION_BGMODE, LOCATION_BGMODE_ID, true, continuousTaskRecord),
        ERR_OK);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(BLUETOOTH_INTERACTION, LOCATION_BGMODE_ID, true,
        continuousTaskRecord), ERR_BGTASK_INVALID_BGMODE);

    continuousTaskRecord->isSystem_ = true;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(BGMODE_SPECIAL_SCENARIO_PROCESSING,
        BGMODE_SPECIAL_SCENARIO_PROCESSING_ID, true, continuousTaskRecord),
        ERR_BGTASK_CONTINUOUS_SYSTEM_APP_NOT_SUPPORT_ACL);

    continuousTaskRecord->isSystem_ = false;
    continuousTaskRecord->bundleName_ = "bundleName";
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(BGMODE_SPECIAL_SCENARIO_PROCESSING,
        BGMODE_SPECIAL_SCENARIO_PROCESSING_ID, true, continuousTaskRecord), ERR_OK);

    continuousTaskRecord->isByRequestObject_ = true;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(BGMODE_MODE_AV_PLAYBACK_AND_RECORD,
        BGMODE_AUDIO_PLAYBACK_ID, true, continuousTaskRecord), ERR_OK);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(BGMODE_MODE_AV_PLAYBACK_AND_RECORD,
        BGMODE_AUDIO_RECORDING_ID, true, continuousTaskRecord), ERR_OK);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeType(BGMODE_MODE_AV_PLAYBACK_AND_RECORD,
        BGMODE_VOIP_ID, true, continuousTaskRecord), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_004
 * @tc.desc: test GetBackgroundModeInfo.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_004, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    EXPECT_EQ(bgContinuousTaskMgr_->GetBackgroundModeInfo(1, "abilityName"), 0u);

    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["abilityName"] = 1;
    info.appName_ = "appName";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    EXPECT_EQ(bgContinuousTaskMgr_->GetBackgroundModeInfo(1, "test"), 0u);
    EXPECT_EQ(bgContinuousTaskMgr_->GetBackgroundModeInfo(1, "abilityName"), 1u);
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
}

/**
 * @tc.name: BgTaskManagerUnitTest_005
 * @tc.desc: test SendContinuousTaskNotification.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_005, TestSize.Level1)
{
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->bgModeId_ = 1;
    continuousTaskRecord->bgModeIds_.clear();
    continuousTaskRecord->bgModeIds_.push_back(continuousTaskRecord->bgModeId_);
    continuousTaskRecord->isNewApi_ = false;
    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(continuousTaskRecord),
        ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);
    continuousTaskRecord->isNewApi_ = true;
    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(continuousTaskRecord),
        ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);
    continuousTaskRecord->bgModeId_ = INVALID_BGMODE_ID;
    continuousTaskRecord->bgModeIds_.clear();
    continuousTaskRecord->bgModeIds_.push_back(continuousTaskRecord->bgModeId_);
    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(continuousTaskRecord),
        ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);

    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["abilityName"] = 1;
    info.appName_ = "appName";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);
    continuousTaskRecord->uid_ = 1;
    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(continuousTaskRecord),
        ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);
    continuousTaskRecord->bgModeId_ = 1;
    continuousTaskRecord->bgModeIds_.clear();
    continuousTaskRecord->bgModeIds_.push_back(continuousTaskRecord->bgModeId_);
    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(continuousTaskRecord), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_006
 * @tc.desc: test StopContinuousTask.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_006, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    bgContinuousTaskMgr_->StopContinuousTask(1, 1, 1, "");
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->StopContinuousTask(-1, 1, 1, "");
    SleepForFC();
    bgContinuousTaskMgr_->StopContinuousTask(1, 1, 1, "");
    SleepForFC();

    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = TEST_NUM_ONE;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_TWO;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord2->uid_ = TEST_NUM_ONE;
    continuousTaskRecord2->bgModeId_ = TEST_NUM_THREE;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord3 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord3->uid_ = TEST_NUM_TWO;
    continuousTaskRecord3->bgModeId_ = TEST_NUM_TWO;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord4 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord4->uid_ = TEST_NUM_TWO;
    continuousTaskRecord4->bgModeId_ = TEST_NUM_THREE;

    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key3"] = continuousTaskRecord3;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key4"] = continuousTaskRecord4;
    bgContinuousTaskMgr_->StopContinuousTask(-1, 1, 1, "");
    SleepForFC();
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();

    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key3"] = continuousTaskRecord3;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key4"] = continuousTaskRecord4;
    bgContinuousTaskMgr_->StopContinuousTask(1, 1, 1, "");
    SleepForFC();
    EXPECT_TRUE(true);
}

/**
 * @tc.name: BgTaskManagerUnitTest_007
 * @tc.desc: test GetContinuousTaskApps.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_007, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->isSysReady_.store(false);
    std::vector<std::shared_ptr<ContinuousTaskCallbackInfo>> list;
    EXPECT_EQ(bgContinuousTaskMgr_->GetContinuousTaskApps(list), ERR_BGTASK_SYS_NOT_READY);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->GetContinuousTaskApps(list), ERR_OK);


    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = continuousTaskRecord;
    EXPECT_EQ(bgContinuousTaskMgr_->GetContinuousTaskApps(list), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_008
 * @tc.desc: test ShellDump.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_008, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::vector<std::string> dumpOption;
    dumpOption.emplace_back("-C");
    std::vector<std::string> dumpInfo;
    EXPECT_EQ(bgContinuousTaskMgr_->ShellDump(dumpOption, dumpInfo), ERR_BGTASK_SYS_NOT_READY);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    dumpOption.emplace_back("--all");
    EXPECT_EQ(bgContinuousTaskMgr_->ShellDump(dumpOption, dumpInfo), ERR_OK);
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = continuousTaskRecord;
    EXPECT_EQ(bgContinuousTaskMgr_->ShellDump(dumpOption, dumpInfo), ERR_OK);
    dumpOption.pop_back();
    dumpOption.emplace_back("--cancel_all");
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    EXPECT_EQ(bgContinuousTaskMgr_->ShellDump(dumpOption, dumpInfo), ERR_OK);
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = continuousTaskRecord;
    EXPECT_EQ(bgContinuousTaskMgr_->ShellDump(dumpOption, dumpInfo), ERR_OK);
    dumpOption.pop_back();
    dumpOption.emplace_back("--cancel");
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    EXPECT_EQ(bgContinuousTaskMgr_->ShellDump(dumpOption, dumpInfo), ERR_OK);
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = continuousTaskRecord;
    EXPECT_EQ(bgContinuousTaskMgr_->ShellDump(dumpOption, dumpInfo), ERR_OK);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    dumpOption.pop_back();
    dumpOption.emplace_back("invalid");
    EXPECT_EQ(bgContinuousTaskMgr_->ShellDump(dumpOption, dumpInfo), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_010
 * @tc.desc: test StopContinuousTaskByUser.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_010, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    EXPECT_FALSE(bgContinuousTaskMgr_->StopContinuousTaskByUser("key"));
    bgContinuousTaskMgr_->isSysReady_.store(true);
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = continuousTaskRecord;
    EXPECT_TRUE(bgContinuousTaskMgr_->StopContinuousTaskByUser("key"));
}

/**
 * @tc.name: BgTaskManagerUnitTest_011
 * @tc.desc: test OnRemoteSubscriberDied.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_011, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    bgContinuousTaskMgr_->OnRemoteSubscriberDied(nullptr);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->OnRemoteSubscriberDied(nullptr);
    TestBackgroundTaskSubscriber subscriber1 = TestBackgroundTaskSubscriber();
    auto info1 = std::make_shared<SubscriberInfo>(subscriber1.GetImpl(), 1, 1, 0, 0);
    TestBackgroundTaskSubscriber subscriber2 = TestBackgroundTaskSubscriber();
    auto info2 = std::make_shared<SubscriberInfo>(subscriber2.GetImpl(), 1, 1, 0, 0);
    bgContinuousTaskMgr_->bgTaskSubscribers_.emplace_back(info1);
    bgContinuousTaskMgr_->bgTaskSubscribers_.emplace_back(info2);
    bgContinuousTaskMgr_->OnRemoteSubscriberDied(subscriber1.GetImpl());
    EXPECT_TRUE(true);
}

/**
 * @tc.name: BgTaskManagerUnitTest_012
 * @tc.desc: test OnAbilityStateChanged.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V issueI99HSB
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_012, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    bgContinuousTaskMgr_->OnAbilityStateChanged(-1, "test", -1);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->OnAbilityStateChanged(-1, "test", -1);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->bgTaskSubscribers_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = 1;
    continuousTaskRecord->abilityName_ = "test";
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = continuousTaskRecord;
    bgContinuousTaskMgr_->OnAbilityStateChanged(-1, "test", -1);
    bgContinuousTaskMgr_->OnAbilityStateChanged(1, "test1", -1);
    bgContinuousTaskMgr_->OnAbilityStateChanged(-1, "test1", -1);
    bgContinuousTaskMgr_->OnAbilityStateChanged(1, "test", -1);
    EXPECT_TRUE(true);
}

/**
 * @tc.name: BgTaskManagerUnitTest_013
 * @tc.desc: test OnAppStopped.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V issueIALCBZ
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_013, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    bgContinuousTaskMgr_->OnAppStopped(1);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->OnAppStopped(1);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = 1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = continuousTaskRecord;
    bgContinuousTaskMgr_->OnAppStopped(-1);
    bgContinuousTaskMgr_->OnAppStopped(1);
    EXPECT_TRUE(true);
}

/**
 * @tc.name: BgTaskManagerUnitTest_014
 * @tc.desc: test OnContinuousTaskChanged.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_014, TestSize.Level1)
{
    bgContinuousTaskMgr_->OnContinuousTaskChanged(nullptr, ContinuousTaskEventTriggerType::TASK_START);
    bgContinuousTaskMgr_->bgTaskSubscribers_.clear();
    auto continuousTaskInfo =  std::make_shared<ContinuousTaskRecord>();
    bgContinuousTaskMgr_->OnContinuousTaskChanged(continuousTaskInfo, ContinuousTaskEventTriggerType::TASK_START);
    TestBackgroundTaskSubscriber subscriber = TestBackgroundTaskSubscriber();
    auto info = std::make_shared<SubscriberInfo>(subscriber.GetImpl(), 1, 1, 0, 0);
    bgContinuousTaskMgr_->bgTaskSubscribers_.emplace_back(info);
    bgContinuousTaskMgr_->OnContinuousTaskChanged(continuousTaskInfo, ContinuousTaskEventTriggerType::TASK_START);
    bgContinuousTaskMgr_->OnContinuousTaskChanged(continuousTaskInfo, ContinuousTaskEventTriggerType::TASK_UPDATE);
    bgContinuousTaskMgr_->OnContinuousTaskChanged(continuousTaskInfo, ContinuousTaskEventTriggerType::TASK_CANCEL);
    EXPECT_TRUE(true);
}

/**
 * @tc.name: BgTaskManagerUnitTest_015
 * @tc.desc: test OnBundleInfoChanged.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_015, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    bgContinuousTaskMgr_->OnBundleInfoChanged("action", "bundleName", -1, -1, -1);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->OnBundleInfoChanged(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_ADDED,
        "bundleName", -1, -1, -1);

    bgContinuousTaskMgr_->OnBundleInfoChanged(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_DATA_CLEARED,
        "bundleName", -1, -1, -1);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->bgTaskSubscribers_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = TEST_NUM_ONE;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord2->uid_ = TEST_NUM_TWO;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    bgContinuousTaskMgr_->OnBundleInfoChanged(EventFwk::CommonEventSupport::COMMON_EVENT_PACKAGE_DATA_CLEARED,
        "bundleName", 1, -1, -1);
    EXPECT_TRUE(true);
}

/**
 * @tc.name: BgTaskManagerUnitTest_016
 * @tc.desc: test OnAccountsStateChanged.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_016, TestSize.Level1)
{
    bgContinuousTaskMgr_->OnAccountsStateChanged(1);
    bgContinuousTaskMgr_->OnAccountsStateChanged(1);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->userId_ = 1;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord2->userId_ = DEFAULT_USERID;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    bgContinuousTaskMgr_->OnAccountsStateChanged(1);
    EXPECT_TRUE(true);
}

/**
 * @tc.name: BgTaskManagerUnitTest_017
 * @tc.desc: test HandleAppContinuousTaskStop.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_017, TestSize.Level1)
{
    bgContinuousTaskMgr_->HandleAppContinuousTaskStop(1);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = 1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = continuousTaskRecord;
    bgContinuousTaskMgr_->HandleAppContinuousTaskStop(1);
    EXPECT_TRUE(true);
}

/**
 * @tc.name: BgTaskManagerUnitTest_033
 * @tc.desc: test CheckPersistenceData.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_033, TestSize.Level1)
{
#ifdef DISTRIBUTED_NOTIFICATION_ENABLE
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->pid_ = TEST_NUM_ONE;
    continuousTaskRecord1->notificationLabel_ = "label1";

    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord2->pid_ = TEST_NUM_TWO;
    continuousTaskRecord2->notificationLabel_ = "label1";
    continuousTaskRecord2->notificationId_ = 100;

    std::vector<AppExecFwk::RunningProcessInfo> allProcesses;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    bgContinuousTaskMgr_->CheckPersistenceData(allProcesses);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 0);

    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    AppExecFwk::RunningProcessInfo processInfo1;
    processInfo1.pid_ = TEST_NUM_ONE;
    AppExecFwk::RunningProcessInfo processInfo2;
    processInfo2.pid_ = TEST_NUM_TWO;
    allProcesses.push_back(processInfo1);
    allProcesses.push_back(processInfo2);
    bgContinuousTaskMgr_->CheckPersistenceData(allProcesses);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 2);
#endif
}

/**
 * @tc.name: BgTaskManagerUnitTest_034
 * @tc.desc: test HandleStopContinuousTask.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_034, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = TEST_NUM_ONE;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_ONE;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = TEST_NUM_ONE;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_TWO;

    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    bgContinuousTaskMgr_->HandleStopContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, TEST_NUM_ONE, "");
    EXPECT_NE((int32_t)bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 0);
}

/**
 * @tc.name: BgTaskManagerUnitTest_035
 * @tc.desc: test HandleStopContinuousTask.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_035, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->HandleStopContinuousTask(0, 0, 0, "");
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 0);

    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = 1;
    continuousTaskRecord1->bgModeIds_ = {1};
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 1);

    bgContinuousTaskMgr_->HandleStopContinuousTask(1, 0, 1, "");
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 0);

    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 1);
    bgContinuousTaskMgr_->HandleStopContinuousTask(1, 0, 0xFF, "");
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 0);

    std::string mapKey = std::to_string(continuousTaskRecord1->uid_) + SEPARATOR + continuousTaskRecord1->abilityName_ +
        SEPARATOR + std::to_string(continuousTaskRecord1->abilityId_);
    bgContinuousTaskMgr_->continuousTaskInfosMap_[mapKey] = continuousTaskRecord1;
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 1);
    bgContinuousTaskMgr_->HandleStopContinuousTask(1, 0, 0, mapKey);
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 0);
}

/**
 * @tc.name: BgTaskManagerUnitTest_036
 * @tc.desc: test SubscriberChange.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_036, TestSize.Level1)
{
    TestBackgroundTaskSubscriber subscriber1 = TestBackgroundTaskSubscriber();
    auto info = std::make_shared<SubscriberInfo>(subscriber1.GetImpl(), 1, 1, 0, 0);
    bgContinuousTaskMgr_->AddSubscriberInner(info);
    EXPECT_EQ(bgContinuousTaskMgr_->AddSubscriberInner(info), ERR_BGTASK_OBJECT_EXISTS);
    bgContinuousTaskMgr_->bgTaskSubscribers_.clear();
    EXPECT_EQ(bgContinuousTaskMgr_->RemoveSubscriberInner(subscriber1.GetImpl()), ERR_BGTASK_INVALID_PARAM);
}

/**
 * @tc.name: BgTaskManagerUnitTest_037
 * @tc.desc: test DumpAllTaskInfo.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_037, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->pid_ = TEST_NUM_ONE;
    continuousTaskRecord1->notificationLabel_ = "label1";

    std::shared_ptr<WantAgentInfo> info = std::make_shared<WantAgentInfo>();
    info->bundleName_ = "wantAgentBundleName";
    info->abilityName_ = "wantAgentAbilityName";
    continuousTaskRecord1->wantAgentInfo_ = info;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    std::vector<std::string> dumpInfo;
    bgContinuousTaskMgr_->DumpAllTaskInfo(dumpInfo);
    EXPECT_NE((int32_t)dumpInfo.size(), 0);
}

/**
 * @tc.name: BgTaskManagerUnitTest_038
 * @tc.desc: test DumpCancelTask.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_038, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->pid_ = TEST_NUM_ONE;
    continuousTaskRecord1->notificationLabel_ = "label1";

    std::vector<std::string> dumpOption;
    dumpOption.emplace_back("param1");
    dumpOption.emplace_back("param2");
    dumpOption.emplace_back("key1");

    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->DumpCancelTask(dumpOption, false);
    dumpOption.pop_back();
    dumpOption.emplace_back("key2");
    bgContinuousTaskMgr_->DumpCancelTask(dumpOption, false);
    EXPECT_NE((int32_t)dumpOption.size(), 0);
}

/**
 * @tc.name: BgTaskManagerUnitTest_043
 * @tc.desc: test RequestBackgroundRunningForInner.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_043, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    EXPECT_EQ(bgContinuousTaskMgr_->RequestBackgroundRunningForInner(nullptr), ERR_BGTASK_SYS_NOT_READY);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->RequestBackgroundRunningForInner(nullptr), ERR_BGTASK_CHECK_TASK_PARAM);
    sptr<ContinuousTaskParamForInner> taskParam = sptr<ContinuousTaskParamForInner>(
        new ContinuousTaskParamForInner(1, 1, true));
    EXPECT_EQ(bgContinuousTaskMgr_->StartBackgroundRunningForInner(taskParam, 200200), ERR_OK);
    taskParam->isStart_ = false;
    EXPECT_EQ(bgContinuousTaskMgr_->StopBackgroundRunningForInner(taskParam, 200200), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_044
 * @tc.desc: test CheckBgmodeTypeForInner.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_044, TestSize.Level1)
{
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeTypeForInner(0), ERR_BGTASK_INVALID_BGMODE);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeTypeForInner(1), ERR_OK);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckBgmodeTypeForInner(10), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_045
 * @tc.desc: test CheckProcessUidInfo.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_045, TestSize.Level1)
{
    std::vector<AppExecFwk::RunningProcessInfo> allProcesses;

    AppExecFwk::RunningProcessInfo info1;
    info1.uid_ = TEST_NUM_ONE;
    allProcesses.push_back(info1);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckProcessUidInfo(allProcesses, TEST_NUM_TWO), false);
    AppExecFwk::RunningProcessInfo info2;
    info2.uid_ = TEST_NUM_TWO;
    allProcesses.push_back(info2);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckProcessUidInfo(allProcesses, TEST_NUM_TWO), true);
}

/**
 * @tc.name: BgTaskManagerUnitTest_046
 * @tc.desc: test SendContinuousTaskNotification.
 * @tc.type: FUNC
 * @tc.require: issueI5IRJK issueI4QT3W issueI4QU0V
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_046, TestSize.Level1)
{
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->bgModeId_ = 2;
    continuousTaskRecord->isNewApi_ = true;
    continuousTaskRecord->uid_ = 1;

    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["abilityName"] = 2;
    info.appName_ = "appName";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(continuousTaskRecord), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_047
 * @tc.desc: test GetNotificationText.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_047, TestSize.Level1)
{
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->bgModeIds_.push_back(2);
    EXPECT_NE(bgContinuousTaskMgr_->GetNotificationText(continuousTaskRecord), "");

    continuousTaskRecord->bgModeIds_.push_back(1);
    EXPECT_NE(bgContinuousTaskMgr_->GetNotificationText(continuousTaskRecord), "");

    continuousTaskRecord->bgSubModeIds_.push_back(1);
    EXPECT_NE(bgContinuousTaskMgr_->GetNotificationText(continuousTaskRecord), "");
}

/**
 * @tc.name: BgTaskManagerUnitTest_048
 * @tc.desc: test CheckSubMode.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_048, TestSize.Level1)
{
    std::shared_ptr<AAFwk::Want> want = std::make_shared<AAFwk::Want>();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSubMode(want, continuousTaskRecord), ERR_OK);

    want->SetParam(BG_TASK_SUB_MODE_TYPE, 0);
    continuousTaskRecord->bgModeIds_.push_back(1);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSubMode(want, continuousTaskRecord), ERR_BGTASK_CHECK_TASK_PARAM);

    want->SetParam(BG_TASK_SUB_MODE_TYPE, 1);
    continuousTaskRecord->bgModeIds_.push_back(1);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSubMode(want, continuousTaskRecord), ERR_BGTASK_CHECK_TASK_PARAM);

    continuousTaskRecord->bgModeIds_.push_back(5);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSubMode(want, continuousTaskRecord), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_049
 * @tc.desc: test CheckNotificationText.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_049, TestSize.Level1)
{
    std::string notificationText {""};
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->bgModeIds_.clear();
    record->bgModeIds_.push_back(2);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckNotificationText(notificationText, record), ERR_OK);

    record->bgModeIds_.clear();
    record->bgModeIds_.push_back(100);
    bgContinuousTaskMgr_->continuousTaskText_.clear();
    EXPECT_EQ(bgContinuousTaskMgr_->CheckNotificationText(notificationText, record),
        ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);

    record->bgModeIds_.clear();
    record->bgModeIds_.push_back(5);
    record->bgSubModeIds_.push_back(1);
    bgContinuousTaskMgr_->continuousTaskSubText_.clear();
    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskText_), PROMPT_NUMS, "bgmmode_test");
    EXPECT_EQ(bgContinuousTaskMgr_->CheckNotificationText(notificationText, record),
        ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);

    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskSubText_), PROMPT_NUMS, "bgmsubmode_test");
    EXPECT_EQ(bgContinuousTaskMgr_->CheckNotificationText(notificationText, record), ERR_OK);

    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskSubText_), PROMPT_NUMS, "bgmsubmode_test");
    EXPECT_EQ(bgContinuousTaskMgr_->CheckNotificationText(notificationText, record), ERR_OK);

    record->bgModeIds_.clear();
    record->bgModeIds_.push_back(11);
    record->bgSubModeIds_.clear();
    record->bgSubModeIds_.push_back(9);
    bgContinuousTaskMgr_->continuousTaskSubText_.clear();
    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskSubText_), PROMPT_NUMS, "bgmsubmode_test");
    EXPECT_EQ(bgContinuousTaskMgr_->CheckNotificationText(notificationText, record), ERR_OK);

    record->bgModeIds_.clear();
    record->bgModeIds_.push_back(11);
    record->bgSubModeIds_.clear();
    record->bgSubModeIds_.push_back(10);
    bgContinuousTaskMgr_->continuousTaskSubText_.clear();
    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskSubText_), PROMPT_NUMS, "bgmsubmode_test");
    EXPECT_EQ(bgContinuousTaskMgr_->CheckNotificationText(notificationText, record), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_050
 * @tc.desc: test SuspendContinuousTask.
 * @tc.type: FUNC
 * @tc.require: issueIC6B53
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_050, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->isSysReady_.store(false);
    bgContinuousTaskMgr_->SuspendContinuousTask(1, 1, 4, "");
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->SuspendContinuousTask(-1, 1, 4, "");
    SleepForFC();
    bgContinuousTaskMgr_->SuspendContinuousTask(1, 1, 4, "");
    EXPECT_TRUE(bgContinuousTaskMgr_->continuousTaskInfosMap_.empty());
}

/**
 * @tc.name: BgTaskManagerUnitTest_051
 * @tc.desc: test HandleSuspendContinuousTask.
 * @tc.type: FUNC
 * @tc.require: issueIC6B53
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_051, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = TEST_NUM_ONE;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_ONE;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = TEST_NUM_ONE;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_TWO;

    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    // 查不到对应的key值
    bgContinuousTaskMgr_->HandleSuspendContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, 4, "");
    EXPECT_NE((int32_t)bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 0);
    // 查到对应的key值
    bgContinuousTaskMgr_->HandleSuspendContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, 4, "key1");
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 2);
}

/**
 * @tc.name: BgTaskManagerUnitTest_052
 * @tc.desc: test ActiveContinuousTask.
 * @tc.type: FUNC
 * @tc.require: issueIC6B53
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_052, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->isSysReady_.store(false);
    bgContinuousTaskMgr_->ActiveContinuousTask(1, 1, "");
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->ActiveContinuousTask(1, 1, "");
    SleepForFC();
    bgContinuousTaskMgr_->ActiveContinuousTask(1, 1, "");
    EXPECT_TRUE(bgContinuousTaskMgr_->continuousTaskInfosMap_.empty());
}

/**
 * @tc.name: BgTaskManagerUnitTest_053
 * @tc.desc: test HandleActiveContinuousTask.
 * @tc.type: FUNC
 * @tc.require: issueIC6B53
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_053, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = TEST_NUM_ONE;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_ONE;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = TEST_NUM_ONE;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_TWO;

    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    // 暂停长时任务
    bgContinuousTaskMgr_->HandleSuspendContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, 4, "key1");
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 2);
    // 恢复长时任务
    bgContinuousTaskMgr_->HandleActiveContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, "");
    bgContinuousTaskMgr_->HandleActiveContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, "key1");
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 2);
}

/**
 * @tc.name: GetAllContinuousTasks_001
 * @tc.desc: test GetAllContinuousTasks interface.
 * @tc.type: FUNC
 * @tc.require: issueIBY0DN
 */
HWTEST_F(BgContinuousTaskMgrTest, GetAllContinuousTasks_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    std::vector<std::shared_ptr<ContinuousTaskInfo>> list;
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasks(list), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasks(list), ERR_OK);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->abilityName_ = "abilityName";
    continuousTaskRecord1->uid_ = 1;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_TWO;
    continuousTaskRecord1->bgModeIds_.push_back(TEST_NUM_TWO);
    continuousTaskRecord1->bgSubModeIds_.push_back(TEST_NUM_TWO);
    continuousTaskRecord1->notificationId_ = 1;
    continuousTaskRecord1->continuousTaskId_ = 1;
    continuousTaskRecord1->abilityId_ = 1;
    std::shared_ptr<WantAgentInfo> info = std::make_shared<WantAgentInfo>();
    info->bundleName_ = "wantAgentBundleName";
    info->abilityName_ = "wantAgentAbilityName";
    continuousTaskRecord1->wantAgentInfo_ = info;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;

    std::vector<std::shared_ptr<ContinuousTaskInfo>> list2;
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasks(list2), ERR_OK);
}

/**
 * @tc.name: GetAllContinuousTasks_002
 * @tc.desc: test GetAllContinuousTasks interface.
 * @tc.type: FUNC
 * @tc.require: issuesICRZHF
 */
HWTEST_F(BgContinuousTaskMgrTest, GetAllContinuousTasks_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    std::vector<std::shared_ptr<ContinuousTaskInfo>> list;
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasks(list, true), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasks(list, true), ERR_OK);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->abilityName_ = "abilityName";
    continuousTaskRecord1->uid_ = 1;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_TWO;
    continuousTaskRecord1->bgModeIds_.push_back(TEST_NUM_TWO);
    continuousTaskRecord1->bgSubModeIds_.push_back(TEST_NUM_TWO);
    continuousTaskRecord1->notificationId_ = 1;
    continuousTaskRecord1->continuousTaskId_ = 1;
    continuousTaskRecord1->abilityId_ = 1;
    continuousTaskRecord1->suspendState_ = true;

    std::shared_ptr<WantAgentInfo> info = std::make_shared<WantAgentInfo>();
    info->bundleName_ = "wantAgentBundleName";
    info->abilityName_ = "wantAgentAbilityName";
    continuousTaskRecord1->wantAgentInfo_ = info;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;

    std::vector<std::shared_ptr<ContinuousTaskInfo>> list2;
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasks(list2, false), ERR_OK);
    EXPECT_TRUE(list2.empty());
}

/**
 * @tc.name: GetAllContinuousTasksInner_001
 * @tc.desc: test GetAllContinuousTasksInner interface.
 * @tc.type: FUNC
 * @tc.require: issuesICRZHF
 */
HWTEST_F(BgContinuousTaskMgrTest, GetAllContinuousTasksInner_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->abilityName_ = "abilityName";
    continuousTaskRecord1->uid_ = 1;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_TWO;
    continuousTaskRecord1->bgModeIds_.push_back(TEST_NUM_TWO);
    continuousTaskRecord1->bgSubModeIds_.push_back(TEST_NUM_TWO);
    continuousTaskRecord1->notificationId_ = 1;
    continuousTaskRecord1->continuousTaskId_ = 1;
    continuousTaskRecord1->abilityId_ = 1;
    continuousTaskRecord1->suspendState_ = true;

    std::shared_ptr<WantAgentInfo> info = std::make_shared<WantAgentInfo>();
    info->bundleName_ = "wantAgentBundleName";
    info->abilityName_ = "wantAgentAbilityName";
    continuousTaskRecord1->wantAgentInfo_ = info;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;

    std::vector<std::shared_ptr<ContinuousTaskInfo>> list3;
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasksInner(100, list3, true), ERR_OK);
    EXPECT_TRUE(list3.empty());
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasksInner(1, list3, true), ERR_OK);
    EXPECT_FALSE(list3.empty());
}

/**
 * @tc.name: RequestGetContinuousTasksByUidForInner_001
 * @tc.desc: test RequestGetContinuousTasksByUidForInner interface.
 * @tc.type: FUNC
 * @tc.require: issueIBY0DN
 */
HWTEST_F(BgContinuousTaskMgrTest, RequestGetContinuousTasksByUidForInner_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    std::vector<std::shared_ptr<ContinuousTaskInfo>> list;
    int32_t uid = 1;
    EXPECT_EQ(bgContinuousTaskMgr_->RequestGetContinuousTasksByUidForInner(uid, list), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->abilityName_ = "abilityName";
    continuousTaskRecord1->uid_ = 1;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_TWO;
    continuousTaskRecord1->bgModeIds_.push_back(TEST_NUM_TWO);
    continuousTaskRecord1->bgSubModeIds_.push_back(TEST_NUM_TWO);
    continuousTaskRecord1->notificationId_ = 1;
    continuousTaskRecord1->continuousTaskId_ = 1;
    continuousTaskRecord1->abilityId_ = 1;
    std::shared_ptr<WantAgentInfo> info = std::make_shared<WantAgentInfo>();
    info->bundleName_ = "wantAgentBundleName";
    info->abilityName_ = "wantAgentAbilityName";
    continuousTaskRecord1->wantAgentInfo_ = info;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    uid = 2;
    EXPECT_EQ(bgContinuousTaskMgr_->RequestGetContinuousTasksByUidForInner(uid, list), ERR_OK);

    uid = 1;
    std::vector<std::shared_ptr<ContinuousTaskInfo>> list2;
    EXPECT_EQ(bgContinuousTaskMgr_->RequestGetContinuousTasksByUidForInner(uid, list2), ERR_OK);
}

/**
 * @tc.name: AVSessionNotifyUpdateNotification_001
 * @tc.desc: test AVSessionNotifyUpdateNotification interface.
 * @tc.type: FUNC
 * @tc.require: issueIC9VN9
 */
HWTEST_F(BgContinuousTaskMgrTest, AVSessionNotifyUpdateNotification_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    int32_t uid = 0;
    int32_t pid = 1;
    EXPECT_EQ(bgContinuousTaskMgr_->AVSessionNotifyUpdateNotification(uid, pid, true), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->AVSessionNotifyUpdateNotification(uid, pid, true), ERR_BGTASK_CHECK_TASK_PARAM);
}

/**
 * @tc.name: AVSessionNotifyUpdateNotification_002
 * @tc.desc: test AVSessionNotifyUpdateNotification interface.
 * @tc.type: FUNC
 * @tc.require: issueIC9VN9
 */
HWTEST_F(BgContinuousTaskMgrTest, AVSessionNotifyUpdateNotification_002, TestSize.Level1)
{
    int32_t uid = 0;
    int32_t pid = 1;
    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->AVSessionNotifyUpdateNotificationInner(uid, pid, true),
        ERR_BGTASK_OBJECT_NOT_EXIST);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    uid = 1;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = 1;
    continuousTaskRecord1->bgModeId_ = 2;
    continuousTaskRecord1->isNewApi_ = true;
    continuousTaskRecord1->notificationId_ = 1;
    continuousTaskRecord1->continuousTaskId_ = 1;
    continuousTaskRecord1->notificationLabel_ = "label1";

    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["abilityName"] = 2;
    info.appName_ = "appName";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    EXPECT_EQ(bgContinuousTaskMgr_->AVSessionNotifyUpdateNotificationInner(uid, pid, true), ERR_OK);
    EXPECT_EQ(bgContinuousTaskMgr_->AVSessionNotifyUpdateNotificationInner(uid, pid, false), ERR_OK);
}

/**
 * @tc.name: AVSessionNotifyUpdateNotification_003
 * @tc.desc: test AVSessionNotifyUpdateNotification interface.
 * @tc.type: FUNC
 * @tc.require: 828
 */
HWTEST_F(BgContinuousTaskMgrTest, AVSessionNotifyUpdateNotification_003, TestSize.Level1)
{
    int32_t uid = 0;
    int32_t pid = 1;
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    uid = 1;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = uid;
    continuousTaskRecord1->bgModeIds_.push_back(BGMODE_AUDIO_PLAYBACK_ID);
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    EXPECT_EQ(bgContinuousTaskMgr_->AVSessionNotifyUpdateNotificationInner(uid, pid, false), ERR_OK);
    continuousTaskRecord1->bgModeIds_.push_back(LOCATION_BGMODE_ID);
    EXPECT_EQ(bgContinuousTaskMgr_->AVSessionNotifyUpdateNotificationInner(uid, pid, false), ERR_OK);
}

/**
 * @tc.name: AVSessionNotifyUpdateNotification_004
 * @tc.desc: test AVSessionNotifyUpdateNotification interface.
 * @tc.type: FUNC
 * @tc.require: 828
 */
HWTEST_F(BgContinuousTaskMgrTest, AVSessionNotifyUpdateNotification_004, TestSize.Level1)
{
    int32_t uid = 0;
    int32_t pid = 1;
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    uid = 1;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = uid;
    continuousTaskRecord1->audioDetectFail_ = true;
    continuousTaskRecord1->bgModeIds_.push_back(BGMODE_AUDIO_PLAYBACK_ID);
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    EXPECT_EQ(bgContinuousTaskMgr_->AVSessionNotifyUpdateNotificationInner(uid, pid, false), ERR_OK);
}

/**
 * @tc.name: HandleActiveContinuousTask_RestoreAudioNotification_001
 * @tc.desc: test audio suspend without subscriber then active restores notification.
 * @tc.type: FUNC
 * @tc.require: issueICT1ZV
 */
HWTEST_F(BgContinuousTaskMgrTest, HandleActiveContinuousTask_RestoreAudioNotification_001, TestSize.Level1)
{
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = TEST_NUM_ONE;
    record->bgModeId_ = BGMODE_AUDIO_PLAYBACK_ID;
    record->bgModeIds_.push_back(BGMODE_AUDIO_PLAYBACK_ID);
    record->notificationId_ = 1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = record;

    bgContinuousTaskMgr_->HandleSuspendContinuousAudioTask(TEST_NUM_ONE);
    EXPECT_TRUE(record->audioDetectFail_);
    EXPECT_FALSE(record->suspendState_);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 1);

    bgContinuousTaskMgr_->HandleActiveContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, "key1");
    EXPECT_FALSE(record->audioDetectFail_);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 1);
}

/**
 * @tc.name: HandleActiveContinuousTask_RestoreSuspendedTask_001
 * @tc.desc: test StartBackgroundRunningInner triggers active when existing task is suspended.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, HandleActiveContinuousTask_RestoreSuspendedTask_001, TestSize.Level1)
{
    auto taskRecord = CreateTestTaskRecord(10001, "com.test.bundle", "EntryAbility",
        static_cast<uint32_t>(BackgroundMode::AUDIO_PLAYBACK));
    taskRecord->isFromWebview_ = true;

    auto existRecord = CreateTestTaskRecord(10001, "com.test.bundle", "EntryAbility",
        static_cast<uint32_t>(BackgroundMode::AUDIO_PLAYBACK));
    existRecord->suspendState_ = true;
    std::string mapKey = std::to_string(existRecord->uid_) + SEPARATOR + existRecord->abilityName_ +
        SEPARATOR + std::to_string(existRecord->abilityId_);
    bgContinuousTaskMgr_->continuousTaskInfosMap_[mapKey] = existRecord;

    ErrCode result = bgContinuousTaskMgr_->StartBackgroundRunningInner(taskRecord);

    EXPECT_EQ(result, ERR_OK);
    EXPECT_FALSE(existRecord->suspendState_);
}

/**
 * @tc.name: BgTaskManagerUnitTest_054
 * @tc.desc: test SendContinuousTaskNotification.
 * @tc.type: FUNC
 * @tc.require: issueICC87K
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_054, TestSize.Level1)
{
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["abilityName"] = 1;
    info.appName_ = "appName";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);
    continuousTaskRecord->uid_ = 1;
    continuousTaskRecord->bgModeId_ = 2;
    continuousTaskRecord->bgModeIds_.clear();
    continuousTaskRecord->bgModeIds_.push_back(continuousTaskRecord->bgModeId_);
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(continuousTaskRecord), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_057
 * @tc.desc: test SuspendContinuousAudioTask.
 * @tc.type: FUNC
 * @tc.require: issueICT1ZV
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_057, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();

    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = TEST_NUM_ONE;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_TWO;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->SuspendContinuousAudioTask(1);
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 1);
}

/**
 * @tc.name: BgTaskManagerUnitTest_058
 * @tc.desc: test HandleSuspendContinuousAudioTask.
 * @tc.type: FUNC
 * @tc.require: issueICT1ZV
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_058, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->bgModeId_ = 2;
    continuousTaskRecord->bgModeIds_.push_back(continuousTaskRecord->bgModeId_);
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
    bgContinuousTaskMgr_->HandleSuspendContinuousAudioTask(1);
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_.size(), 1);
}

/**
 * @tc.name: BgTaskManagerUnitTest_059
 * @tc.desc: test CheckCombinedTaskNotification.
 * @tc.type: FUNC
 * @tc.require: issueICUX92
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_059, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bool sendNotification = true;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->bgModeId_ = 2;
    continuousTaskRecord->isByRequestObject_ = true;
    continuousTaskRecord->bgModeIds_.push_back(continuousTaskRecord->bgModeId_);
    // 不需要合并
    EXPECT_EQ(bgContinuousTaskMgr_->CheckCombinedTaskNotification(continuousTaskRecord, sendNotification), ERR_OK);

    continuousTaskRecord->combinedNotificationTaskId_ = TEST_NUM_ONE;
    continuousTaskRecord->isCombinedTaskNotification_ = true;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = nullptr;
    // 需要合并，但没有任务
    EXPECT_EQ(bgContinuousTaskMgr_->CheckCombinedTaskNotification(continuousTaskRecord, sendNotification),
        ERR_BGTASK_CONTINUOUS_TASKID_INVALID);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord2->uid_ = TEST_NUM_ONE + 1;
    continuousTaskRecord2->bgModeId_ = 2;
    continuousTaskRecord2->bgModeIds_.push_back(continuousTaskRecord->bgModeId_);
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord2;
    // 需要合并，任务uid不相等
    EXPECT_EQ(bgContinuousTaskMgr_->CheckCombinedTaskNotification(continuousTaskRecord, sendNotification),
        ERR_BGTASK_CONTINUOUS_TASKID_INVALID);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    continuousTaskRecord2->continuousTaskId_ = TEST_NUM_ONE + 1;
    // 需要合并，任务id不相等
    EXPECT_EQ(bgContinuousTaskMgr_->CheckCombinedTaskNotification(continuousTaskRecord, sendNotification),
        ERR_BGTASK_CONTINUOUS_TASKID_INVALID);
}

/**
 * @tc.name: BgTaskManagerUnitTest_060
 * @tc.desc: test CheckCombinedTaskNotification.
 * @tc.type: FUNC
 * @tc.require: issueICUX92
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_060, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bool sendNotification = true;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->combinedNotificationTaskId_ = TEST_NUM_ONE;
    continuousTaskRecord->isCombinedTaskNotification_ = true;
    continuousTaskRecord->isByRequestObject_ = true;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord2->uid_ = TEST_NUM_ONE;
    continuousTaskRecord2->continuousTaskId_ = TEST_NUM_ONE;
    continuousTaskRecord2->isCombinedTaskNotification_ = false;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord2;
    // 需要合并，任务不支持合并
    EXPECT_EQ(bgContinuousTaskMgr_->CheckCombinedTaskNotification(continuousTaskRecord, sendNotification),
        ERR_BGTASK_CONTINUOUS_NOT_MERGE_COMBINED_FALSE);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    continuousTaskRecord2->isCombinedTaskNotification_ = true;
    continuousTaskRecord2->notificationId_ = -1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord2;
    // 需要合并，任务没有通知
    EXPECT_EQ(bgContinuousTaskMgr_->CheckCombinedTaskNotification(continuousTaskRecord, sendNotification),
        ERR_BGTASK_CONTINUOUS_NOT_MERGE_NOTIFICATION_NOT_EXIST);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    continuousTaskRecord->bgModeId_ = 2;
    continuousTaskRecord->bgModeIds_.clear();
    continuousTaskRecord->bgModeIds_.push_back(2);
    continuousTaskRecord2->bgModeId_ = 3;
    continuousTaskRecord2->bgModeIds_.clear();
    continuousTaskRecord2->bgModeIds_.push_back(3);
    continuousTaskRecord2->notificationId_ = 1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord2;
    // 需要合并，任务主类型不相等
    EXPECT_EQ(bgContinuousTaskMgr_->CheckCombinedTaskNotification(continuousTaskRecord, sendNotification),
        ERR_BGTASK_CONTINUOUS_MODE_OR_SUBMODE_TYPE_MISMATCH);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    continuousTaskRecord->bgSubModeIds_.clear();
    continuousTaskRecord->bgSubModeIds_.push_back(2);
    continuousTaskRecord2->bgSubModeIds_.clear();
    continuousTaskRecord2->bgSubModeIds_.push_back(3);
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord2;
    // 需要合并，任务子类型不相等
    EXPECT_EQ(bgContinuousTaskMgr_->CheckCombinedTaskNotification(continuousTaskRecord, sendNotification),
        ERR_BGTASK_CONTINUOUS_MODE_OR_SUBMODE_TYPE_MISMATCH);
}

/**
 * @tc.name: BgTaskManagerUnitTest_061
 * @tc.desc: test CheckCombinedTaskNotification.
 * @tc.type: FUNC
 * @tc.require: issueICUX92
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_061, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bool sendNotification = true;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->combinedNotificationTaskId_ = TEST_NUM_ONE;
    continuousTaskRecord->isCombinedTaskNotification_ = true;
    continuousTaskRecord->bgModeId_ = 1;
    continuousTaskRecord->bgModeIds_.clear();
    continuousTaskRecord->bgModeIds_.push_back(1);
    continuousTaskRecord->bgSubModeIds_.clear();
    continuousTaskRecord->bgSubModeIds_.push_back(2);
    continuousTaskRecord->isByRequestObject_ = true;

    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord2->uid_ = TEST_NUM_ONE;
    continuousTaskRecord2->continuousTaskId_ = TEST_NUM_ONE;
    continuousTaskRecord2->isCombinedTaskNotification_ = true;
    continuousTaskRecord2->bgModeId_ = 1;
    continuousTaskRecord2->bgModeIds_.clear();
    continuousTaskRecord2->bgModeIds_.push_back(1);
    continuousTaskRecord2->bgSubModeIds_.clear();
    continuousTaskRecord2->bgSubModeIds_.push_back(2);
    continuousTaskRecord2->notificationId_ = 1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord2;
    // 需要合并，任务类型包含上传下载，申请失败
    EXPECT_EQ(bgContinuousTaskMgr_->CheckCombinedTaskNotification(continuousTaskRecord, sendNotification),
        ERR_BGTASK_CONTINUOUS_DATA_TRANSFER_NOT_MERGE_NOTIFICATION);
}

/**
 * @tc.name: BgTaskManagerUnitTest_062
 * @tc.desc: start background runnging use api 21 api test.
 * @tc.type: FUNC
 * @tc.require: issueICUX92
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_062, TestSize.Level1)
{
    EXPECT_EQ(bgContinuousTaskMgr_->StopBackgroundRunning("ability1", 1, 1), ERR_BGTASK_OBJECT_NOT_EXIST);
}

/**
 * @tc.name: BgTaskManagerUnitTest_063
 * @tc.desc: update background runnging use api 21 api test.
 * @tc.type: FUNC
 * @tc.require: issueICWHAG
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_063, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam(true, 1,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {1}, 1);
    taskParam->isByRequestObject_ = true;
    taskParam->bgModeId_ = 1;
    taskParam->updateTaskId_ = -1;
    taskParam->bgModeIds_.clear();
    taskParam->bgModeIds_.push_back(1);
    taskParam->bgSubModeIds_.clear();
    taskParam->bgSubModeIds_.push_back(3);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    // 更新的任务ID为-1， 非法参数
    EXPECT_EQ(bgContinuousTaskMgr_->UpdateBackgroundRunning(taskParam), ERR_BGTASK_CONTINUOUS_TASKID_INVALID);

    taskParam->updateTaskId_ = 1;
    // 更新的任务ID为1， 但没有对应任务
    EXPECT_EQ(bgContinuousTaskMgr_->UpdateBackgroundRunning(taskParam), ERR_BGTASK_OBJECT_NOT_EXIST);

    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->continuousTaskId_ = TEST_NUM_ONE;
    continuousTaskRecord->isByRequestObject_ = true;
    continuousTaskRecord->abilityId_ = 1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
    // 更新的任务ID为1， 有对应任务，但传入的任务类型没有配置
    EXPECT_EQ(bgContinuousTaskMgr_->UpdateBackgroundRunning(taskParam), ERR_BGTASK_INVALID_BGMODE);

    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    continuousTaskRecord->bgModeId_ = 1;
    continuousTaskRecord->bgModeIds_.clear();
    continuousTaskRecord->bgModeIds_.push_back(1);
    continuousTaskRecord->bgSubModeIds_.clear();
    continuousTaskRecord->bgSubModeIds_.push_back(3);
    continuousTaskRecord->abilityName_ = "ability1";
    continuousTaskRecord->bundleName_ = "Entry";
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
    EXPECT_EQ(bgContinuousTaskMgr_->UpdateBackgroundRunning(taskParam), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_064
 * @tc.desc: update background runnging use api 21 api test.
 * @tc.type: FUNC
 * @tc.require: issueICWHAG
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_064, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam(true, 4,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {4}, 1);
    taskParam->isByRequestObject_ = true;
    taskParam->bgModeId_ = 4;
    taskParam->bgModeIds_.clear();
    taskParam->bgModeIds_.push_back(4);
    taskParam->bgSubModeIds_.clear();
    taskParam->bgSubModeIds_.push_back(2);
    taskParam->updateTaskId_ = 1;

    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->continuousTaskId_ = TEST_NUM_ONE;
    continuousTaskRecord->isByRequestObject_ = true;
    continuousTaskRecord->abilityId_ = 1;
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    continuousTaskRecord->bgModeId_ = 4;
    continuousTaskRecord->bgModeIds_.clear();
    continuousTaskRecord->bgModeIds_.push_back(4);
    continuousTaskRecord->bgSubModeIds_.clear();
    continuousTaskRecord->bgSubModeIds_.push_back(2);
    continuousTaskRecord->isCombinedTaskNotification_ = false;
    std::shared_ptr<WantAgentInfo> wantInfo = std::make_shared<WantAgentInfo>();
    wantInfo->bundleName_ = "wantAgentBundleName";
    wantInfo->abilityName_ = "wantAgentAbilityName";
    continuousTaskRecord->wantAgentInfo_ = wantInfo;
    continuousTaskRecord->abilityName_ = "ability1";
    continuousTaskRecord->bundleName_ = "Entry";
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
    // 需要的任务没有合并，更新成功
    EXPECT_EQ(bgContinuousTaskMgr_->UpdateBackgroundRunning(taskParam), ERR_OK);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    continuousTaskRecord->isCombinedTaskNotification_ = true;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
     // 需要的任务有合并，前后类型一致，更新成功
    EXPECT_EQ(bgContinuousTaskMgr_->UpdateBackgroundRunning(taskParam), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_065
 * @tc.desc: update background runnging use api 21 api test.
 * @tc.type: FUNC
 * @tc.require: issueICWHAG
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_065, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam(true, 5,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {5}, 1);
    taskParam->isByRequestObject_ = true;
    taskParam->bgModeId_ = 5;
    taskParam->bgModeIds_.clear();
    taskParam->bgModeIds_.push_back(5);
    taskParam->bgSubModeIds_.clear();
    taskParam->bgSubModeIds_.push_back(2);
    taskParam->updateTaskId_ = 1;

    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->continuousTaskId_ = TEST_NUM_ONE;
    continuousTaskRecord->isByRequestObject_ = true;
    continuousTaskRecord->abilityId_ = 1;
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    continuousTaskRecord->bgModeId_ = 4;
    continuousTaskRecord->bgModeIds_.clear();
    continuousTaskRecord->bgModeIds_.push_back(4);
    continuousTaskRecord->bgSubModeIds_.clear();
    continuousTaskRecord->bgSubModeIds_.push_back(2);
    continuousTaskRecord->isCombinedTaskNotification_ = true;
    std::shared_ptr<WantAgentInfo> wantInfo = std::make_shared<WantAgentInfo>();
    wantInfo->bundleName_ = "wantAgentBundleName";
    wantInfo->abilityName_ = "wantAgentAbilityName";
    continuousTaskRecord->wantAgentInfo_ = wantInfo;
    continuousTaskRecord->abilityName_ = "ability1";
    continuousTaskRecord->bundleName_ = "Entry";
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
    // 需要的任务有合并，前后类型不一致，返回失败
    EXPECT_EQ(bgContinuousTaskMgr_->UpdateBackgroundRunning(taskParam),
        ERR_BGTASK_CONTINUOUS_UPDATE_FAIL_SAME_MODE_AND_MERGED);
}

/**
 * @tc.name: BgTaskManagerUnitTest_066
 * @tc.desc: IsModeSupported test.
 * @tc.type: FUNC
 * @tc.require: issueICWHAG
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_066, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam(true, 5,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {5}, 1);
    taskParam->bgModeIds_.clear();
    taskParam->bgModeIds_.push_back(5);
    taskParam->bgSubModeIds_.clear();
    taskParam->bgSubModeIds_.push_back(1);
    EXPECT_EQ(bgContinuousTaskMgr_->IsModeSupported(taskParam), ERR_BGTASK_SYS_NOT_READY);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    // 申请非taskkeeping长时任务
    EXPECT_EQ(bgContinuousTaskMgr_->IsModeSupported(taskParam), ERR_OK);
    // 申请taskkeeping长时任务
    taskParam->bgModeIds_.clear();
    taskParam->bgModeIds_.push_back(9);
    taskParam->bgSubModeIds_.clear();
    taskParam->bgSubModeIds_.push_back(2);
    EXPECT_EQ(bgContinuousTaskMgr_->IsModeSupported(taskParam),
        ERR_BGTASK_CONTINUOUS_SYSTEM_APP_NOT_SUPPORT_ACL);
}

/**
 * @tc.name: BgTaskManagerUnitTest_067
 * @tc.desc: CheckPermissionForInner test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_067, TestSize.Level1)
{
    // 非特权应用申请
    sptr<ContinuousTaskParamForInner> taskParam = sptr<ContinuousTaskParamForInner>(
        new ContinuousTaskParamForInner(1, 1, true));
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckPermissionForInner(taskParam, 100));
    // callkit 申请VOIP
    taskParam->bgModeId_ = BGMODE_VOIP_ID;
    EXPECT_TRUE(bgContinuousTaskMgr_->CheckPermissionForInner(taskParam, CALL_KIT_SA_UID));
    // callkit 申请非VOIP
    taskParam->bgModeId_ = LOCATION_BGMODE_ID;
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckPermissionForInner(taskParam, CALL_KIT_SA_UID));
    // 运动健康申请WORKOUT
    taskParam->bgModeId_ = BGMODE_WORKOUT_ID;
    EXPECT_TRUE(bgContinuousTaskMgr_->CheckPermissionForInner(taskParam, HEALTHSPORT_SA_UID));
    // 运动健康申请非WORKOUT
    taskParam->bgModeId_ = LOCATION_BGMODE_ID;
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckPermissionForInner(taskParam, HEALTHSPORT_SA_UID));
    // webview申请AUDIO_PLAYBACK
    taskParam->bgModeId_ = BGMODE_AUDIO_PLAYBACK_ID;
    EXPECT_TRUE(bgContinuousTaskMgr_->CheckPermissionForInner(taskParam, 1));
    // webview申请非AUDIO_PLAYBACK
    taskParam->bgModeId_ = LOCATION_BGMODE_ID;
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckPermissionForInner(taskParam, 1));
}

/**
 * @tc.name: BgTaskManagerUnitTest_068
 * @tc.desc: ContinuousTaskRecord test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_068, TestSize.Level1)
{
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->subNotificationId_ = 1;
    continuousTaskRecord->subNotificationLabel_ = "test";
    EXPECT_EQ(continuousTaskRecord->GetSubNotificationId(), 1);
    EXPECT_EQ(continuousTaskRecord->GetSubNotificationLabel(), "test");
}

/**
 * @tc.name: BgTaskManagerUnitTest_071
 * @tc.desc: test GetMainAbilityLabel.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_071, TestSize.Level1)
{
    std::string mainAbilityLabel;
    mainAbilityLabel = bgContinuousTaskMgr_->GetMainAbilityLabel("test_bundleName", 0);
    EXPECT_EQ(mainAbilityLabel, "label");
    mainAbilityLabel = bgContinuousTaskMgr_->GetMainAbilityLabel("com.ohos.sceneboard", 0);
    EXPECT_NE(mainAbilityLabel, "");
}

/**
 * @tc.name: BannerNotificationRecord_001
 * @tc.desc: BannerNotificationRecord test.
 * @tc.type: FUNC
 * @tc.require: 752
 */
HWTEST_F(BgContinuousTaskMgrTest, BannerNotificationRecord_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->HisysEventRequestAuth(nullptr);
    std::shared_ptr<BannerNotificationRecord> bannerNotification = std::make_shared<BannerNotificationRecord>();
    bannerNotification->SetBundleName("bundleName");
    bannerNotification->SetNotificationLabel("notificationLabel");
    bannerNotification->SetAppName("appName");
    bannerNotification->SetUid(1);
    bannerNotification->SetNotificationId(1);
    bannerNotification->SetAuthResult(1);
    bannerNotification->SetUserId(1);
    bannerNotification->SetAppIndex(1);
    EXPECT_EQ(bannerNotification->GetBundleName(), "bundleName");
    EXPECT_EQ(bannerNotification->GetUid(), 1);
    EXPECT_EQ(bannerNotification->GetNotificationId(), 1);
    EXPECT_EQ(bannerNotification->GetNotificationLabel(), "notificationLabel");
    EXPECT_EQ(bannerNotification->GetAppName(), "appName");
    EXPECT_EQ(bannerNotification->GetAuthResult(), 1);
    EXPECT_EQ(bannerNotification->GetUserId(), 1);
    EXPECT_EQ(bannerNotification->GetAppIndex(), 1);
    std::string data = bannerNotification->ParseToJsonStr();
    nlohmann::json recordJson = nlohmann::json::parse(data, nullptr, false);
    bgContinuousTaskMgr_->HisysEventRequestAuth(bannerNotification);
    auto ret = bannerNotification->ParseFromJson(recordJson);
    EXPECT_TRUE(ret);
}

/**
 * @tc.name: BannerNotificationRecord_002
 * @tc.desc: BannerNotificationRecord test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BannerNotificationRecord_002, TestSize.Level1)
{
    std::shared_ptr<BannerNotificationRecord> bannerNotification = std::make_shared<BannerNotificationRecord>(
        "bundleName", 1, 1, "label", "appName");
    nlohmann::json root;
    auto ret = bannerNotification->ParseFromJson(root);
    EXPECT_FALSE(ret);

    auto root2 = nlohmann::json::array();
    ret = bannerNotification->ParseFromJson(root2);
    EXPECT_FALSE(ret);

    auto root3 = nlohmann::json::object();
    ret = bannerNotification->ParseFromJson(root3);
    EXPECT_FALSE(ret);

    root3["bundleName"] = "bundleName";
    root3["uid"] = 1;
    root3["notificationId"] = 1;
    root3["notificationLabel"] = "notificationLabel";
    root3["appName"] = "appName";
    root3["authResult"] = 3;
    root3["userId"] = 0;
    root3["appIndex"] = "1";
    ret = bannerNotification->ParseFromJson(root3);
    EXPECT_FALSE(ret);
}

/**
 * @tc.name: ATC_EnableContinuousTaskRequest_001
 * @tc.desc: EnableContinuousTaskRequest test.
 * @tc.type: FUNC
 * @tc.require: 781
 */
HWTEST_F(BgContinuousTaskMgrTest, ATC_EnableContinuousTaskRequest_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    ErrCode result = bgContinuousTaskMgr_->EnableContinuousTaskRequest(123, true);
    EXPECT_EQ(result, ERR_BGTASK_SYS_NOT_READY);
}

/**
 * @tc.name: ATC_EnableContinuousTaskRequest_002
 * @tc.desc: EnableContinuousTaskRequest test.
 * @tc.type: FUNC
 * @tc.require: 781
 */
HWTEST_F(BgContinuousTaskMgrTest, ATC_EnableContinuousTaskRequest_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    ErrCode result = bgContinuousTaskMgr_->EnableContinuousTaskRequest(123, true);
    EXPECT_EQ(result, ERR_OK);

    result = bgContinuousTaskMgr_->EnableContinuousTaskRequest(123, false);
    EXPECT_EQ(result, ERR_OK);
}

/**
 * @tc.name: SetBackgroundTaskState_001
 * @tc.desc: SetBackgroundTaskState test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, SetBackgroundTaskState_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    EXPECT_EQ(bgContinuousTaskMgr_->SetBackgroundTaskState(nullptr), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->SetBackgroundTaskState(nullptr), ERR_BGTASK_CHECK_TASK_PARAM);
    // userId参数非法
    std::shared_ptr<BackgroundTaskStateInfo> taskParam = std::make_shared<BackgroundTaskStateInfo>();
    taskParam->SetUserId(-1);
    EXPECT_EQ(bgContinuousTaskMgr_->SetBackgroundTaskState(taskParam),
        ERR_BGTASK_CONTINUOUS_BACKGROUND_TASK_PARAM_INVALID);
    // appIndex参数非法
    taskParam->SetUserId(100);
    taskParam->SetAppIndex(-1);
    EXPECT_EQ(bgContinuousTaskMgr_->SetBackgroundTaskState(taskParam),
        ERR_BGTASK_CONTINUOUS_BACKGROUND_TASK_PARAM_INVALID);
    // bundleName参数非法
    taskParam->SetAppIndex(0);
    taskParam->SetBundleName("");
    EXPECT_EQ(bgContinuousTaskMgr_->SetBackgroundTaskState(taskParam),
        ERR_BGTASK_CONTINUOUS_BACKGROUND_TASK_PARAM_INVALID);
    // 权限参数非法
    taskParam->SetBundleName("bundleName");
    taskParam->SetUserAuthResult(-1);
    EXPECT_EQ(bgContinuousTaskMgr_->SetBackgroundTaskState(taskParam),
        ERR_BGTASK_CONTINUOUS_BACKGROUND_TASK_PARAM_INVALID);
    taskParam->SetUserAuthResult(static_cast<int32_t>(UserAuthResult::END));
    EXPECT_EQ(bgContinuousTaskMgr_->SetBackgroundTaskState(taskParam),
        ERR_BGTASK_CONTINUOUS_BACKGROUND_TASK_PARAM_INVALID);
    // 无记录时，添加
    taskParam->SetUserAuthResult(static_cast<int32_t>(UserAuthResult::GRANTED_ONCE));
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    bgContinuousTaskMgr_->SetBackgroundTaskState(taskParam);
    EXPECT_FALSE(bgContinuousTaskMgr_->bannerNotificationRecord_.empty());
    // 有记录时更新
    taskParam->SetUserAuthResult(static_cast<int32_t>(UserAuthResult::GRANTED_ALWAYS));
    EXPECT_EQ(bgContinuousTaskMgr_->SetBackgroundTaskState(taskParam), ERR_OK);
}

/**
 * @tc.name: GetBackgroundTaskState_001
 * @tc.desc: GetBackgroundTaskState test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, GetBackgroundTaskState_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    uint32_t authResult = 0;
    EXPECT_EQ(bgContinuousTaskMgr_->GetBackgroundTaskState(nullptr, authResult), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->GetBackgroundTaskState(nullptr, authResult), ERR_BGTASK_CHECK_TASK_PARAM);
    // userId参数非法
    std::shared_ptr<BackgroundTaskStateInfo> taskParam = std::make_shared<BackgroundTaskStateInfo>();
    taskParam->SetUserId(-1);
    EXPECT_EQ(bgContinuousTaskMgr_->GetBackgroundTaskState(taskParam, authResult),
        ERR_BGTASK_CONTINUOUS_BACKGROUND_TASK_PARAM_INVALID);
    // appIndex参数非法
    taskParam->SetUserId(100);
    taskParam->SetAppIndex(-1);
    EXPECT_EQ(bgContinuousTaskMgr_->GetBackgroundTaskState(taskParam, authResult),
        ERR_BGTASK_CONTINUOUS_BACKGROUND_TASK_PARAM_INVALID);
    // bundleName参数非法
    taskParam->SetAppIndex(0);
    taskParam->SetBundleName("");
    EXPECT_EQ(bgContinuousTaskMgr_->GetBackgroundTaskState(taskParam, authResult),
        ERR_BGTASK_CONTINUOUS_BACKGROUND_TASK_PARAM_INVALID);
    // 无对应记录时
    taskParam->SetBundleName("bundleName");
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    EXPECT_EQ(bgContinuousTaskMgr_->GetBackgroundTaskState(taskParam, authResult), ERR_OK);
    // 有记录时更新
    taskParam->SetUserAuthResult(static_cast<int32_t>(UserAuthResult::GRANTED_ALWAYS));
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    bgContinuousTaskMgr_->SetBackgroundTaskState(taskParam);
    EXPECT_EQ(bgContinuousTaskMgr_->GetBackgroundTaskState(taskParam, authResult), ERR_OK);
}

/**
 * @tc.name: SetLiveViewInfo_001
 * @tc.desc: SetLiveViewInfo test.
 * @tc.type: FUNC
 * @tc.require: 788
 */
HWTEST_F(BgContinuousTaskMgrTest, SetLiveViewInfo_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    int32_t uid = 1;
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "NAVIGATION");
    EXPECT_EQ(bgContinuousTaskMgr_->liveViewInfo_.count(uid), 1);

    bgContinuousTaskMgr_->SetLiveViewInfo(uid, false, "NAVIGATION");
    EXPECT_EQ(bgContinuousTaskMgr_->liveViewInfo_.count(uid), 0);
}
/**
 * @tc.name: CheckLiveViewInfo_001
 * @tc.desc: CheckLiveViewInfo test.
 * @tc.type: FUNC
 * @tc.require: 788
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckLiveViewInfo_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    int32_t uid = 1;
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "EVENTNAME");
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));

    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "NAVIGATION");
    uid = 2;
    record->uid_ = uid;
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));

    uid = 1;
    record->uid_ = uid;
    record->bgModeId_ = 4;
    record->bgModeIds_.clear();
    record->bgModeIds_.push_back(4);
    EXPECT_TRUE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));
    record->bgModeIds_.push_back(2);
    EXPECT_TRUE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));
    record->bgModeIds_.push_back(3);
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));
}

/**
 * @tc.name: CheckLiveViewInfo_002
 * @tc.desc: CheckLiveViewInfo test.
 * @tc.type: FUNC
 * @tc.require: 788
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckLiveViewInfo_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    int32_t uid = 100;

    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;

    // --- PROGRESS + SPECIAL_SCENARIO_PROCESSING ---
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "PROGRESS");

    // SPECIAL_SCENARIO_PROCESSING only -> suppressed
    record->bgModeIds_ = {BackgroundMode::SPECIAL_SCENARIO_PROCESSING};
    EXPECT_TRUE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));
    // SPECIAL_SCENARIO_PROCESSING + non-liveViewType (WORKOUT) -> still suppressed
    record->bgModeIds_ = {BackgroundMode::SPECIAL_SCENARIO_PROCESSING, BackgroundMode::AUDIO_PLAYBACK};
    EXPECT_TRUE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));
    // SPECIAL_SCENARIO_PROCESSING + other liveViewType (LOCATION) -> NOT suppressed
    record->bgModeIds_ = {BackgroundMode::SPECIAL_SCENARIO_PROCESSING, BackgroundMode::LOCATION};
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));
}

/**
 * @tc.name: CancelBgTaskNotification_001
 * @tc.desc: CancelBgTaskNotification test.
 * @tc.type: FUNC
 * @tc.require: 788
 */
HWTEST_F(BgContinuousTaskMgrTest, CancelBgTaskNotification_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    int32_t uid = 1;
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();

    bgContinuousTaskMgr_->CancelBgTaskNotification(uid);

    record->uid_ = uid;
    record->notificationId_ = -1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = record;
    bgContinuousTaskMgr_->CancelBgTaskNotification(uid);
    EXPECT_EQ(record->GetNotificationId(), -1);

    record->notificationId_ = 1;
    record->bgModeId_ = 4;
    record->bgModeIds_.push_back(4);
    record->bgModeIds_.push_back(3);
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = record;
    bgContinuousTaskMgr_->CancelBgTaskNotification(uid);
    EXPECT_EQ(record->GetNotificationId(), 1);
}

/**
 * @tc.name: SendNotificationByLiveViewCancel_001
 * @tc.desc: SendNotificationByLiveViewCancel test.
 * @tc.type: FUNC
 * @tc.require: 788
 */
HWTEST_F(BgContinuousTaskMgrTest, SendNotificationByLiveViewCancel_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    int32_t uid = 1;
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();

    bgContinuousTaskMgr_->SendNotificationByLiveViewCancel(uid);
    record->uid_ = uid;
    record->notificationId_ = -1;
    bgContinuousTaskMgr_->SendNotificationByLiveViewCancel(uid);
    EXPECT_EQ(record->GetNotificationId(), -1);
}

/**
 * @tc.name: OnBackup_001
 * @tc.desc: OnBackup test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, OnBackup_001, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    bgContinuousTaskMgr_->isSysReady_.store(false);
    EXPECT_EQ(bgContinuousTaskMgr_->OnBackup(data, reply), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->OnBackup(data, reply), ERR_OK);
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    std::string label = "bundleName";
    std::shared_ptr<BannerNotificationRecord> bannerNotification = std::make_shared<BannerNotificationRecord>();
    bannerNotification->SetBundleName("bundleName");
    bannerNotification->SetUserId(100);
    bannerNotification->SetAuthResult(UserAuthResult::GRANTED_ONCE);
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace(label, bannerNotification);
    bgContinuousTaskMgr_->RefreshAuthRecord();
    EXPECT_EQ(bgContinuousTaskMgr_->OnBackup(data, reply), ERR_OK);
}

/**
 * @tc.name: OnRestore_001
 * @tc.desc: OnRestore test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, OnRestore_001, TestSize.Level1)
{
    MessageParcel data;
    MessageParcel reply;
    bgContinuousTaskMgr_->isSysReady_.store(false);
    EXPECT_EQ(bgContinuousTaskMgr_->OnRestore(data, reply), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_NE(bgContinuousTaskMgr_->OnRestore(data, reply), ERR_OK);
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    // 构造备份数据
    std::shared_ptr<BannerNotificationRecord> bannerNotification1 = std::make_shared<BannerNotificationRecord>();
    bannerNotification1->SetBundleName("bundleName1");
    bannerNotification1->SetUserId(100);
    bannerNotification1->SetAuthResult(UserAuthResult::GRANTED_ONCE);
    std::string label1 = "notificationLabel1";
    std::shared_ptr<BannerNotificationRecord> bannerNotification2 = std::make_shared<BannerNotificationRecord>();
    bannerNotification2->SetBundleName("bundleName2");
    bannerNotification2->SetUserId(200);
    bannerNotification2->SetAuthResult(UserAuthResult::GRANTED_ALWAYS);
    std::string label2 = "notificationLabel2";
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace(label1, bannerNotification1);
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace(label2, bannerNotification2);
    EXPECT_EQ(bgContinuousTaskMgr_->bannerNotificationRecord_.size(), 2);
    // 数据持久化
    bgContinuousTaskMgr_->RefreshAuthRecord();
    // 数据备份
    EXPECT_EQ(bgContinuousTaskMgr_->OnBackup(data, reply), ERR_OK);
    // 清除数据缓存
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    // 数据恢复
    EXPECT_NE(bgContinuousTaskMgr_->OnRestore(data, reply), ERR_OK);
    EXPECT_EQ(bgContinuousTaskMgr_->bannerNotificationRecord_.size(), 0);
}

/**
 * @tc.name: GetAllContinuousTasksBySystem_001
 * @tc.desc: test GetAllContinuousTasksBySystem interface.
 * @tc.type: FUNC
 * @tc.require: issueIBY0DN
 */
HWTEST_F(BgContinuousTaskMgrTest, GetAllContinuousTasksBySystem_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    std::vector<std::shared_ptr<ContinuousTaskInfo>> list;
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasksBySystem(list), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasksBySystem(list), ERR_OK);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = nullptr;
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasksBySystem(list), ERR_OK);
    EXPECT_TRUE(list.empty());

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->abilityName_ = "abilityName";
    continuousTaskRecord1->uid_ = 1;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_TWO;
    continuousTaskRecord1->bgModeIds_.push_back(TEST_NUM_TWO);
    continuousTaskRecord1->bgSubModeIds_.push_back(TEST_NUM_TWO);
    continuousTaskRecord1->notificationId_ = 1;
    continuousTaskRecord1->continuousTaskId_ = 1;
    continuousTaskRecord1->abilityId_ = 1;
    std::shared_ptr<WantAgentInfo> info = std::make_shared<WantAgentInfo>();
    info->bundleName_ = "wantAgentBundleName";
    info->abilityName_ = "wantAgentAbilityName";
    continuousTaskRecord1->wantAgentInfo_ = info;
    continuousTaskRecord1->appIndex_ = 1;
    continuousTaskRecord1->bundleName_ = "bundlenName";
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTasksBySystem(list), ERR_OK);
    EXPECT_FALSE(list.empty());
}

/**
 * @tc.name: OnBundleResourcesChanged_001
 * @tc.desc: OnBundleResourcesChanged test.
 * @tc.type: FUNC
 * @tc.require: 822
 */
HWTEST_F(BgContinuousTaskMgrTest, OnBundleResourcesChanged_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    bgContinuousTaskMgr_->OnBundleResourcesChanged();
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->OnBundleResourcesChanged();
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = record;
    record->bgSubModeIds_.push_back(BackgroundMode::LOCATION);
    record->bundleName_ = "bundleName";
    record->userId_ = 1;
    bgContinuousTaskMgr_->OnBundleResourcesChanged();
    record->bgSubModeIds_.push_back(BackgroundMode::DATA_TRANSFER);
    bgContinuousTaskMgr_->OnBundleResourcesChanged();
    EXPECT_FALSE(bgContinuousTaskMgr_->continuousTaskInfosMap_.empty());

    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    std::shared_ptr<BannerNotificationRecord> bannerNotification1 = std::make_shared<BannerNotificationRecord>();
    bannerNotification1->SetBundleName("bundleName");
    bannerNotification1->SetUserId(0);
    bannerNotification1->SetAuthResult(UserAuthResult::GRANTED_ONCE);
    bannerNotification1->SetAppIndex(0);
    bannerNotification1->SetUid(0);
    std::string label = "default";
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace(label, bannerNotification1);
    bgContinuousTaskMgr_->OnBundleResourcesChanged();
    EXPECT_FALSE(bgContinuousTaskMgr_->continuousTaskInfosMap_.empty());
}

/**
 * @tc.name: CheckSpecialNotificationText_001
 * @tc.desc: CheckSpecialNotificationText test.
 * @tc.type: FUNC
 * @tc.require: 814
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckSpecialNotificationText_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskSubText_ = {};
    std::string notificationText = "";
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    bgContinuousTaskMgr_->continuousTaskSubText_ = {"test"};
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSpecialNotificationText(notificationText, record,
        BackgroundMode::BLUETOOTH_INTERACTION), ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);
    record->bgSubModeIds_.push_back(BackgroundTaskSubmode::SUBMODE_NORMAL_NOTIFICATION);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSpecialNotificationText(notificationText, record,
        BackgroundMode::BLUETOOTH_INTERACTION), ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);
    record->bgSubModeIds_.push_back(BackgroundTaskSubmode::SUBMODE_WORK_OUT_NORMAL_NOTIFICATION);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSpecialNotificationText(notificationText, record,
        BackgroundMode::BLUETOOTH_INTERACTION), ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);
    record->bgSubModeIds_.push_back(BackgroundTaskSubmode::SUBMODE_VIDEO_BROADCAST_NORMAL_NOTIFICATION);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSpecialNotificationText(notificationText, record,
        BackgroundMode::BLUETOOTH_INTERACTION), ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);
    record->bgSubModeIds_.push_back(BackgroundTaskSubmode::SUBMODE_MEDIA_PROCESS_NORMAL_NOTIFICATION);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSpecialNotificationText(notificationText, record,
        BackgroundMode::BLUETOOTH_INTERACTION), ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);
}

/**
 * @tc.name: CheckSpecialNotificationText_002
 * @tc.desc: CheckSpecialNotificationText test.
 * @tc.type: FUNC
 * @tc.require: 814
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckSpecialNotificationText_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskSubText_ = {"test", "test1", "test2", "test3"};
    std::string notificationText = "";
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->bgSubModeIds_.push_back(BackgroundTaskSubmode::SUBMODE_WORK_OUT_NORMAL_NOTIFICATION);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSpecialNotificationText(notificationText, record,
        BackgroundMode::BLUETOOTH_INTERACTION), ERR_OK);
    record->bgSubModeIds_.push_back(BackgroundTaskSubmode::SUBMODE_VIDEO_BROADCAST_NORMAL_NOTIFICATION);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSpecialNotificationText(notificationText, record,
        BackgroundMode::BLUETOOTH_INTERACTION), ERR_OK);
    record->bgSubModeIds_.push_back(BackgroundTaskSubmode::SUBMODE_MEDIA_PROCESS_NORMAL_NOTIFICATION);
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSpecialNotificationText(notificationText, record,
        BackgroundMode::BLUETOOTH_INTERACTION), ERR_OK);
}

/**
 * @tc.name: GetAllContinuousTaskApps_001
 * @tc.desc: test GetAllContinuousTaskApps.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, GetAllContinuousTaskApps_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->isSysReady_.store(false);
    std::vector<std::shared_ptr<ContinuousTaskCallbackInfo>> list;
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTaskApps(list), ERR_BGTASK_SYS_NOT_READY);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTaskApps(list), ERR_OK);
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = continuousTaskRecord;
    EXPECT_EQ(bgContinuousTaskMgr_->GetAllContinuousTaskApps(list), ERR_OK);
}

/**
 * @tc.name: SendNotificationByDeteTask_001
 * @tc.desc: test SendNotificationByDeteTask.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, SendNotificationByDeteTask_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->isSysReady_.store(false);
    std::set<std::string> taskKeys;
    EXPECT_EQ(bgContinuousTaskMgr_->SendNotificationByDeteTask(taskKeys), ERR_BGTASK_SYS_NOT_READY);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->SendNotificationByDeteTask(taskKeys), ERR_OK);
    taskKeys.insert("key");
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = record;
    EXPECT_EQ(bgContinuousTaskMgr_->SendNotificationByDeteTask(taskKeys), ERR_OK);
}

/**
 * @tc.name: CheckAbilityTaskNum_001
 * @tc.desc: CheckAbilityTaskNum test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckAbilityTaskNum_001, TestSize.Level1)
{
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    EXPECT_EQ(bgContinuousTaskMgr_->CheckAbilityTaskNum(record), ERR_OK);
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = nullptr;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckAbilityTaskNum(record), ERR_OK);
    record->abilityId_ = 1;
    record->isByRequestObject_ = false;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = record;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckAbilityTaskNum(record), ERR_OK);
    record->isByRequestObject_ = true;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckAbilityTaskNum(record), ERR_OK);
}

/**
 * @tc.name: AllowApplyContinuousTask_001
 * @tc.desc: AllowApplyContinuousTask test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, AllowApplyContinuousTask_001, TestSize.Level1)
{
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->isByRequestObject_ = false;
    EXPECT_EQ(bgContinuousTaskMgr_->AllowApplyContinuousTask(record), ERR_OK);
    record->isByRequestObject_ = true;
    EXPECT_EQ(bgContinuousTaskMgr_->AllowApplyContinuousTask(record), ERR_OK);
    record->isFromWebview_ = true;
    record->uid_ = 1;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckAbilityTaskNum(record), ERR_OK);
    bgContinuousTaskMgr_->appOnForeground_.insert(1);
    EXPECT_EQ(bgContinuousTaskMgr_->AllowApplyContinuousTask(record), ERR_OK);
}

#ifdef GAME_PRE_LAUNCH_ENABLE
/**
 * @tc.name: AllowApplyContinuousTask_002
 * @tc.desc: AllowApplyContinuousTask test with game pre-launch state.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, AllowApplyContinuousTask_002, TestSize.Level1)
{
    int32_t uid = 1;
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    record->isByRequestObject_ = true;

    DelayedSingleton<GamePreLaunchMgr>::GetInstance()->AddGamePreLaunchApp(uid);
    EXPECT_TRUE(DelayedSingleton<GamePreLaunchMgr>::GetInstance()->IsGamePreLaunchApp(uid));

    EXPECT_EQ(bgContinuousTaskMgr_->AllowApplyContinuousTask(record),
        ERR_BGTASK_CONTINUOUS_NOT_APPLY_PRELOAD_STATE);

    // Clean up
    DelayedSingleton<GamePreLaunchMgr>::GetInstance()->RemoveGamePreLaunchApp(uid);
}
#endif

/**
 * @tc.name: OnAppStateChanged_001
 * @tc.desc: OnAppStateChanged test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, OnAppStateChanged_001, TestSize.Level1)
{
    int32_t preloadMode = static_cast<int32_t>(AppExecFwk::PreloadMode::GAME_PRELAUNCH);
    bgContinuousTaskMgr_->isSysReady_.store(false);
    bgContinuousTaskMgr_->OnAppStateChanged(1,
        static_cast<int32_t>(AppExecFwk::ApplicationState::APP_STATE_FOREGROUND), preloadMode);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->OnAppStateChanged(1,
        static_cast<int32_t>(AppExecFwk::ApplicationState::APP_STATE_BACKGROUND), preloadMode);
    EXPECT_EQ(bgContinuousTaskMgr_->appOnForeground_.size(), 0);
    bgContinuousTaskMgr_->OnAppStateChanged(1,
        static_cast<int32_t>(AppExecFwk::ApplicationState::APP_STATE_FOREGROUND), preloadMode);
    EXPECT_NE(bgContinuousTaskMgr_->appOnForeground_.size(), 0);
}

#ifdef GAME_PRE_LAUNCH_ENABLE
/**
 * @tc.name: OnAppStateChanged_002
 * @tc.desc: OnAppStateChanged test with game preload mode.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, OnAppStateChanged_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    int32_t uid = 1001;
    int32_t preloadMode = static_cast<int32_t>(AppExecFwk::PreloadMode::PRELOAD_NONE);

    DelayedSingleton<GamePreLaunchMgr>::GetInstance()->AddGamePreLaunchApp(uid);
    EXPECT_TRUE(DelayedSingleton<GamePreLaunchMgr>::GetInstance()->IsGamePreLaunchApp(uid));

    bgContinuousTaskMgr_->OnAppStateChanged(uid,
        static_cast<int32_t>(AppExecFwk::ApplicationState::APP_STATE_FOREGROUND), preloadMode);
    EXPECT_FALSE(DelayedSingleton<GamePreLaunchMgr>::GetInstance()->IsGamePreLaunchApp(uid));
}

/**
 * @tc.name: OnAppStateChanged_003
 * @tc.desc: OnAppStateChanged test with game preload mode still active.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, OnAppStateChanged_003, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    int32_t uid = 1002;
    int32_t preloadMode = static_cast<int32_t>(AppExecFwk::PreloadMode::GAME_PRELAUNCH);

    DelayedSingleton<GamePreLaunchMgr>::GetInstance()->AddGamePreLaunchApp(uid);
    EXPECT_TRUE(DelayedSingleton<GamePreLaunchMgr>::GetInstance()->IsGamePreLaunchApp(uid));

    bgContinuousTaskMgr_->OnAppStateChanged(uid,
        static_cast<int32_t>(AppExecFwk::ApplicationState::APP_STATE_FOREGROUND), preloadMode);
    EXPECT_TRUE(DelayedSingleton<GamePreLaunchMgr>::GetInstance()->IsGamePreLaunchApp(uid));

    // Clean up
    DelayedSingleton<GamePreLaunchMgr>::GetInstance()->RemoveGamePreLaunchApp(uid);
}
#endif

/**
 * @tc.name: DebugContinuousTaskInner_001
 * @tc.desc: DebugContinuousTaskInner test.
 * @tc.type: FUNC
 * @tc.require: 838
 */
HWTEST_F(BgContinuousTaskMgrTest, DebugContinuousTaskInner_001, TestSize.Level1)
{
    sptr<ContinuousTaskParamForInner> taskParam = sptr<ContinuousTaskParamForInner>(
        new ContinuousTaskParamForInner(1, 1, true));
    bgContinuousTaskMgr_->isSysReady_.store(false);
    EXPECT_EQ(bgContinuousTaskMgr_->DebugContinuousTaskInner(taskParam), ERR_BGTASK_SYS_NOT_READY);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->OnRemoveSystemAbility(1, "test");
    bgContinuousTaskMgr_->OnRemoveSystemAbility(SA_ID_VOIP_CALL_MANAGER, "test");
    bgContinuousTaskMgr_->OnRemoveSystemAbility(SA_ID_HEALTH_SPORT, "test");
    EXPECT_EQ(bgContinuousTaskMgr_->DebugContinuousTaskInner(nullptr), ERR_BGTASK_CHECK_TASK_PARAM);
    EXPECT_EQ(bgContinuousTaskMgr_->DebugContinuousTaskInner(taskParam), ERR_OK);
    taskParam->isStart_ = false;
    EXPECT_EQ(bgContinuousTaskMgr_->DebugContinuousTaskInner(taskParam), ERR_OK);
}

/**
 * @tc.name: OnPermissionDialogButtonClick_001
 * @tc.desc: test OnPermissionDialogButtonClick
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, OnPermissionDialogButtonClick_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->RegisterDialogClickListener();
    EXPECT_NE(bgContinuousTaskMgr_->dialogClickListener_, nullptr);
    EventFwk::CommonEventData eventData;
    bgContinuousTaskMgr_->dialogClickListener_->OnPermissionDialogButtonClick(
        bgContinuousTaskMgr_->handler_, bgContinuousTaskMgr_, eventData);

    AAFwk::Want want;
    want.SetParam("appIndex", std::to_string(0));
    eventData.SetWant(want);
    bgContinuousTaskMgr_->dialogClickListener_->OnPermissionDialogButtonClick(
        bgContinuousTaskMgr_->handler_, bgContinuousTaskMgr_, eventData);

    want.SetParam("bundleUid", std::to_string(0));
    eventData.SetWant(want);
    bgContinuousTaskMgr_->dialogClickListener_->OnPermissionDialogButtonClick(
        bgContinuousTaskMgr_->handler_, bgContinuousTaskMgr_, eventData);

    std::string bundleNameValue = "bundleName";
    want.SetParam("bundleName", bundleNameValue);
    eventData.SetWant(want);
    bgContinuousTaskMgr_->dialogClickListener_->OnPermissionDialogButtonClick(
        bgContinuousTaskMgr_->handler_, bgContinuousTaskMgr_, eventData);

    eventData.SetCode(-1);
    bgContinuousTaskMgr_->dialogClickListener_->OnPermissionDialogButtonClick(
        bgContinuousTaskMgr_->handler_, bgContinuousTaskMgr_, eventData);

    eventData.SetCode(2);
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    std::shared_ptr<BannerNotificationRecord> bannerNotification1 = std::make_shared<BannerNotificationRecord>();
    bannerNotification1->SetBundleName("bundleName");
    bannerNotification1->SetUserId(0);
    bannerNotification1->SetAuthResult(UserAuthResult::GRANTED_ONCE);
    bannerNotification1->SetAppIndex(0);
    bannerNotification1->SetUid(0);
    std::string label = "default";
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace(label, bannerNotification1);
    bgContinuousTaskMgr_->dialogClickListener_->OnPermissionDialogButtonClick(
        bgContinuousTaskMgr_->handler_, bgContinuousTaskMgr_, eventData);

    SleepForFC();
    auto authRecordIter = bgContinuousTaskMgr_->bannerNotificationRecord_.find(label);
    EXPECT_EQ(authRecordIter->second->GetAuthResult(), 2);
}

/**
 * @tc.name: RequestAuthFromUser_001
 * @tc.desc: RequestAuthFromUser test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, RequestAuthFromUser_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    int32_t notificationId = 0;
    EXPECT_EQ(bgContinuousTaskMgr_->RequestAuthFromUser(nullptr, nullptr, notificationId), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->RequestAuthFromUser(nullptr, nullptr, notificationId),
        ERR_BGTASK_CHECK_TASK_PARAM);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam();
    EXPECT_EQ(bgContinuousTaskMgr_->RequestAuthFromUser(taskParam, nullptr, notificationId),
        ERR_BGTASK_CONTINUOUS_CALLBACK_NULL_OR_TYPE_ERR);

    sptr<TestExpiredCallbackStub> expiredCallbackStub = sptr<TestExpiredCallbackStub>(new TestExpiredCallbackStub());
    sptr<ExpiredCallbackProxy> proxy = sptr<ExpiredCallbackProxy>(
        new ExpiredCallbackProxy(expiredCallbackStub->AsObject()));
    taskParam->bgModeIds_.clear();
    taskParam->bgSubModeIds_.clear();
    EXPECT_EQ(bgContinuousTaskMgr_->RequestAuthFromUser(taskParam, proxy, notificationId),
        ERR_BGTASK_CONTINUOUS_MODE_OR_SUBMODE_IS_EMPTY);

    taskParam->bgModeIds_.push_back(BackgroundMode::SPECIAL_SCENARIO_PROCESSING);
    EXPECT_EQ(bgContinuousTaskMgr_->RequestAuthFromUser(taskParam, proxy, notificationId),
        ERR_BGTASK_CONTINUOUS_MODE_OR_SUBMODE_IS_EMPTY);

    taskParam->bgModeIds_.clear();
    taskParam->bgModeIds_.push_back(BackgroundMode::LOCATION);
    taskParam->bgSubModeIds_.push_back(BackgroundTaskSubmode::SUBMODE_MEDIA_PROCESS_NORMAL_NOTIFICATION);
    EXPECT_EQ(bgContinuousTaskMgr_->RequestAuthFromUser(taskParam, proxy, notificationId),
        ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_EMPTY);

    taskParam->bgModeIds_.clear();
    taskParam->bgModeIds_.push_back(BackgroundMode::SPECIAL_SCENARIO_PROCESSING);
    taskParam->bgModeIds_.push_back(BackgroundMode::SPECIAL_SCENARIO_PROCESSING);
    EXPECT_EQ(bgContinuousTaskMgr_->RequestAuthFromUser(taskParam, proxy, notificationId),
        ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_ONLY_ALLOW_ONE_APPLICATION);

    taskParam->bgModeIds_.clear();
    taskParam->bgModeIds_.push_back(BackgroundMode::SPECIAL_SCENARIO_PROCESSING);
    taskParam->bgModeIds_.push_back(BackgroundMode::LOCATION);
    EXPECT_EQ(bgContinuousTaskMgr_->RequestAuthFromUser(taskParam, proxy, notificationId),
        ERR_BGTASK_SPECIAL_SCENARIO_PROCESSING_CONFLICTS_WITH_OTHER_TASK);

    taskParam->bgModeIds_.clear();
    taskParam->bgModeIds_.push_back(BackgroundMode::SPECIAL_SCENARIO_PROCESSING);
    taskParam->bgSubModeIds_.push_back(BackgroundTaskSubmode::SUBMODE_NORMAL_NOTIFICATION);
    EXPECT_EQ(bgContinuousTaskMgr_->RequestAuthFromUser(taskParam, proxy, notificationId),
        ERR_BGTASK_CONTINUOUS_MODE_OR_SUBMODE_TYPE_MISMATCH);

    taskParam->bgSubModeIds_.clear();
    taskParam->bgSubModeIds_.push_back(BackgroundTaskSubmode::SUBMODE_MEDIA_PROCESS_NORMAL_NOTIFICATION);
    bgContinuousTaskMgr_->expiredCallbackMap_.clear();
    bgContinuousTaskMgr_->expiredCallbackMap_["key"] = proxy;
    EXPECT_EQ(bgContinuousTaskMgr_->RequestAuthFromUser(taskParam, proxy, notificationId),
        ERR_BGTASK_CONTINUOUS_SYSTEM_APP_NOT_SUPPORT_ACL);
}

/**
 * @tc.name: CheckSpecialScenarioAuth_001
 * @tc.desc: CheckSpecialScenarioAuth test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckSpecialScenarioAuth_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    int32_t appIndex = 0;
    uint32_t authResult = 0;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSpecialScenarioAuth(appIndex, authResult), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    EXPECT_EQ(bgContinuousTaskMgr_->CheckSpecialScenarioAuth(appIndex, authResult),
        ERR_BGTASK_CONTINUOUS_SYSTEM_APP_NOT_SUPPORT_ACL);
}

/**
 * @tc.name: RemoveAuthRecord_001
 * @tc.desc: RemoveAuthRecord test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, RemoveAuthRecord_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    EXPECT_EQ(bgContinuousTaskMgr_->RemoveAuthRecord(nullptr), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    EXPECT_EQ(bgContinuousTaskMgr_->RemoveAuthRecord(nullptr), ERR_BGTASK_CHECK_TASK_PARAM);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam();
    taskParam->bgSubModeIds_.push_back(BackgroundTaskSubmode::SUBMODE_MEDIA_PROCESS_NORMAL_NOTIFICATION);
    taskParam->bgModeIds_.push_back(BackgroundMode::SPECIAL_SCENARIO_PROCESSING);
    EXPECT_EQ(bgContinuousTaskMgr_->RemoveAuthRecord(taskParam), ERR_OK);
}

/**
 * @tc.name: NotifyAudioStart_001
 * @tc.desc: NotifyAudioStart test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, NotifyAudioStart_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    int32_t uid = 1;
    EXPECT_EQ(bgContinuousTaskMgr_->NotifyAudioStart(uid), ERR_BGTASK_SYS_NOT_READY);

    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    EXPECT_EQ(bgContinuousTaskMgr_->NotifyAudioStart(uid), ERR_OK);

    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->abilityName_ = "abilityName";
    continuousTaskRecord1->uid_ = 1;
    continuousTaskRecord1->bgModeId_ = BGMODE_AUDIO_PLAYBACK_ID;
    continuousTaskRecord1->bgModeIds_.push_back(BGMODE_AUDIO_PLAYBACK_ID);
    continuousTaskRecord1->notificationId_ = 1;
    continuousTaskRecord1->continuousTaskId_ = 1;
    continuousTaskRecord1->abilityId_ = 1;
    std::shared_ptr<WantAgentInfo> info = std::make_shared<WantAgentInfo>();
    info->bundleName_ = "wantAgentBundleName";
    info->abilityName_ = "wantAgentAbilityName";
    continuousTaskRecord1->wantAgentInfo_ = info;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    EXPECT_EQ(bgContinuousTaskMgr_->NotifyAudioStart(uid), ERR_OK);

    continuousTaskRecord1->audioPlayState_ = false;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    EXPECT_EQ(bgContinuousTaskMgr_->NotifyAudioStart(uid), ERR_OK);


            bgContinuousTaskMgr_->continuousTaskText_.clear();
    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskText_), PROMPT_NUMS, "bgmmode_test");
}

/**
 * @tc.name: NotifyAudioStart_002
 * @tc.desc: NotifyAudioStart test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, NotifyAudioStart_002, TestSize.Level1)
{
    int32_t uid = 1;
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->abilityName_ = "abilityName";
    continuousTaskRecord1->uid_ = 1;
    continuousTaskRecord1->bgModeId_ = BGMODE_AUDIO_PLAYBACK_ID;
    continuousTaskRecord1->bgModeIds_.push_back(BGMODE_AUDIO_PLAYBACK_ID);
    continuousTaskRecord1->notificationId_ = 1;
    continuousTaskRecord1->continuousTaskId_ = 1;
    continuousTaskRecord1->abilityId_ = 1;
    std::shared_ptr<WantAgentInfo> info = std::make_shared<WantAgentInfo>();
    info->bundleName_ = "wantAgentBundleName";
    info->abilityName_ = "wantAgentAbilityName";
    continuousTaskRecord1->wantAgentInfo_ = info;
    continuousTaskRecord1->audioPlayState_ = false;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord2->abilityName_ = "abilityName";
    continuousTaskRecord2->uid_ = 1;
    continuousTaskRecord2->bgModeId_ = BGMODE_AUDIO_PLAYBACK_ID;
    continuousTaskRecord2->bgModeIds_.push_back(BGMODE_AUDIO_PLAYBACK_ID);
    continuousTaskRecord2->notificationId_ = 1;
    continuousTaskRecord2->continuousTaskId_ = 1;
    continuousTaskRecord2->abilityId_ = 1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    EXPECT_EQ(bgContinuousTaskMgr_->NotifyAudioStart(uid), ERR_OK);

    continuousTaskRecord2->audioPlayState_ = false;
    continuousTaskRecord2->notificationId_ = -1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    EXPECT_EQ(bgContinuousTaskMgr_->NotifyAudioStart(uid), ERR_OK);

    continuousTaskRecord2->notificationId_ = 1;
    continuousTaskRecord2->uid_ = 2;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    EXPECT_EQ(bgContinuousTaskMgr_->NotifyAudioStart(uid), ERR_OK);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->continuousTaskText_.clear();
    EXPECT_EQ(bgContinuousTaskMgr_->NotifyAudioStart(uid), ERR_OK);

    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskText_), PROMPT_NUMS, "");
    EXPECT_EQ(bgContinuousTaskMgr_->NotifyAudioStart(uid), ERR_OK);

    bgContinuousTaskMgr_->continuousTaskText_.clear();
    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskText_), PROMPT_NUMS, "bgmode_test");
    EXPECT_EQ(bgContinuousTaskMgr_->NotifyAudioStart(uid), ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_072
 * @tc.desc: test BannerNotificationEventObserver::OnBannerNotificationActionButtonClick.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_072, TestSize.Level1)
{
    bgContinuousTaskMgr_->RegisterBannerNotificationClickListener();
    EXPECT_NE(bgContinuousTaskMgr_->bannerNotificationClickListener_, nullptr);

    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    std::shared_ptr<BannerNotificationRecord> bannerNotification1 = std::make_shared<BannerNotificationRecord>();
    bannerNotification1->SetBundleName("bundleName");
    bannerNotification1->SetUserId(0);
    bannerNotification1->SetAuthResult(UserAuthResult::GRANTED_ONCE);
    bannerNotification1->SetAppIndex(0);
    bannerNotification1->SetUid(0);
    std::string label = "default";
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace(label, bannerNotification1);

    EventFwk::CommonEventData eventData;
    bgContinuousTaskMgr_->bannerNotificationClickListener_->OnBannerNotificationActionButtonClick(
        bgContinuousTaskMgr_->handler_, bgContinuousTaskMgr_, eventData);
    auto authRecordIter = bgContinuousTaskMgr_->bannerNotificationRecord_.find(label);
    EXPECT_NE(authRecordIter->second->GetAuthResult(), 4);

    AAFwk::Want want;
    want.SetParam(BGTASK_BANNER_NOTIFICATION_ACTION_PARAM_BTN, BGTASK_BANNER_NOTIFICATION_BTN_ALLOW_ALLOWED);
    eventData.SetWant(want);
    bgContinuousTaskMgr_->bannerNotificationClickListener_->OnBannerNotificationActionButtonClick(
        bgContinuousTaskMgr_->handler_, bgContinuousTaskMgr_, eventData);
    auto authRecordIter1 = bgContinuousTaskMgr_->bannerNotificationRecord_.find(label);
    EXPECT_NE(authRecordIter1->second->GetAuthResult(), 4);

    want.SetParam(BGTASK_BANNER_NOTIFICATION_ACTION_PARAM_UID, 0);
    eventData.SetWant(want);
    bgContinuousTaskMgr_->bannerNotificationClickListener_->OnBannerNotificationActionButtonClick(
        bgContinuousTaskMgr_->handler_, bgContinuousTaskMgr_, eventData);
    auto authRecordIter2 = bgContinuousTaskMgr_->bannerNotificationRecord_.find(label);
    EXPECT_NE(authRecordIter2->second->GetAuthResult(), 4);

    want.SetParam(BGTASK_BANNER_NOTIFICATION_ACTION_LABEL, label);
    eventData.SetWant(want);
    bgContinuousTaskMgr_->bannerNotificationClickListener_->OnBannerNotificationActionButtonClick(
        bgContinuousTaskMgr_->handler_, bgContinuousTaskMgr_, eventData);
    auto authRecordIter3 = bgContinuousTaskMgr_->bannerNotificationRecord_.find(label);
    EXPECT_EQ(authRecordIter3->second->GetAuthResult(), 4);
}

/**
 * @tc.name: StopBannerContinuousTaskByUser_001
 * @tc.desc: StopBannerContinuousTaskByUser test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, StopBannerContinuousTaskByUser_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    std::string label = "bgbanner_100_0_bundleName";
    EXPECT_FALSE(bgContinuousTaskMgr_->StopBannerContinuousTaskByUser(label));

    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    std::shared_ptr<BannerNotificationRecord> bannerNotification = std::make_shared<BannerNotificationRecord>();
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace(label, bannerNotification);
    EXPECT_TRUE(bgContinuousTaskMgr_->StopBannerContinuousTaskByUser(label));
    EXPECT_TRUE(bgContinuousTaskMgr_->bannerNotificationRecord_.empty());

    bannerNotification->SetAuthResult(UserAuthResult::GRANTED_ONCE);
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace(label, bannerNotification);
    EXPECT_TRUE(bgContinuousTaskMgr_->StopBannerContinuousTaskByUser(label));
    EXPECT_FALSE(bgContinuousTaskMgr_->bannerNotificationRecord_.empty());

    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    bannerNotification->SetAuthResult(UserAuthResult::GRANTED_ALWAYS);
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace(label, bannerNotification);
    EXPECT_TRUE(bgContinuousTaskMgr_->StopBannerContinuousTaskByUser(label));
    EXPECT_FALSE(bgContinuousTaskMgr_->bannerNotificationRecord_.empty());
}

/**
 * @tc.name: OnBannerNotificationActionButtonClick_001
 * @tc.desc: OnBannerNotificationActionButtonClick test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, OnBannerNotificationActionButtonClick_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(false);
    int32_t buttonType = BGTASK_BANNER_NOTIFICATION_BTN_ALLOW_TIME;
    int32_t uid = 1;
    std::string label = "bgbanner_100_0_bundleName";
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    std::shared_ptr<BannerNotificationRecord> bannerNotification = std::make_shared<BannerNotificationRecord>();
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace(label, bannerNotification);
    bgContinuousTaskMgr_->OnBannerNotificationActionButtonClick(buttonType, uid, "label");
    auto iter = bgContinuousTaskMgr_->bannerNotificationRecord_.at(label);
    EXPECT_NE(iter->GetAuthResult(), UserAuthResult::GRANTED_ONCE);
    EXPECT_NE(iter->GetAuthResult(), UserAuthResult::GRANTED_ALWAYS);
    bgContinuousTaskMgr_->isSysReady_.store(true);
    // 点击横幅通知按钮-本次允许
    bgContinuousTaskMgr_->OnBannerNotificationActionButtonClick(buttonType, uid, label);
    auto iter2 = bgContinuousTaskMgr_->bannerNotificationRecord_.at(label);
    EXPECT_EQ(iter2->GetAuthResult(), UserAuthResult::GRANTED_ONCE);
    // 未点击横幅通知按钮-始终允许
    buttonType = BGTASK_BANNER_NOTIFICATION_BTN_ALLOW_ALLOWED;
    bgContinuousTaskMgr_->OnBannerNotificationActionButtonClick(buttonType, uid, label);
    auto iter3 = bgContinuousTaskMgr_->bannerNotificationRecord_.at(label);
    EXPECT_EQ(iter3->GetAuthResult(), UserAuthResult::GRANTED_ALWAYS);
}

/**
 * @tc.name: BgTaskManagerUnitTest_073
 * @tc.desc: test continuous task with valid task info.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_073, TestSize.Level2)
{
    bgContinuousTaskMgr_->bgTaskSubscribers_.clear();
    auto validTaskInfo = std::make_shared<ContinuousTaskCallbackInfo>(
        BGMODE_AUDIO_PLAYBACK_ID, 1000, 1000, "abilityName");
    bgContinuousTaskMgr_->NotifySubscribersTaskStart(validTaskInfo);
    bgContinuousTaskMgr_->NotifySubscribersTaskUpdate(validTaskInfo);
    bgContinuousTaskMgr_->NotifySubscribersTaskCancel(validTaskInfo);
    EXPECT_TRUE(BackgroundTaskObserver::GetInstance().CheckContinuousTaskInfo(validTaskInfo));
}
 
/**
 * @tc.name: BgTaskManagerUnitTest_074
 * @tc.desc: test continuous task with invalid task info.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_074, TestSize.Level2)
{
    auto invalidTaskInfo1 = std::make_shared<ContinuousTaskCallbackInfo>(
        BGMODE_AUDIO_PLAYBACK_ID, -1, 1000, "abilityName");
    bgContinuousTaskMgr_->NotifySubscribersTaskStart(invalidTaskInfo1);
    bgContinuousTaskMgr_->NotifySubscribersTaskUpdate(invalidTaskInfo1);
    bgContinuousTaskMgr_->NotifySubscribersTaskCancel(invalidTaskInfo1);
    EXPECT_FALSE(BackgroundTaskObserver::GetInstance().CheckContinuousTaskInfo(invalidTaskInfo1));
}
 
/**
 * @tc.name: BgTaskManagerUnitTest_075
 * @tc.desc: test continuous task with invalid task info.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_075, TestSize.Level2)
{
    auto invalidTaskInfo2 = std::make_shared<ContinuousTaskCallbackInfo>(
        BGMODE_AUDIO_PLAYBACK_ID, 0, 1000, "abilityName");
    bgContinuousTaskMgr_->NotifySubscribersTaskStart(invalidTaskInfo2);
    bgContinuousTaskMgr_->NotifySubscribersTaskUpdate(invalidTaskInfo2);
    bgContinuousTaskMgr_->NotifySubscribersTaskCancel(invalidTaskInfo2);
    EXPECT_FALSE(BackgroundTaskObserver::GetInstance().CheckContinuousTaskInfo(invalidTaskInfo2));
}
 
/**
 * @tc.name: BgTaskManagerUnitTest_076
 * @tc.desc: test continuous task with invalid task info.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_076, TestSize.Level2)
{
    auto invalidTaskInfo3 = std::make_shared<ContinuousTaskCallbackInfo>(
        BGMODE_AUDIO_PLAYBACK_ID, 1000, -1, "abilityName");
    bgContinuousTaskMgr_->NotifySubscribersTaskStart(invalidTaskInfo3);
    bgContinuousTaskMgr_->NotifySubscribersTaskUpdate(invalidTaskInfo3);
    bgContinuousTaskMgr_->NotifySubscribersTaskCancel(invalidTaskInfo3);
    EXPECT_FALSE(BackgroundTaskObserver::GetInstance().CheckContinuousTaskInfo(invalidTaskInfo3));
}
 
/**
 * @tc.name: BgTaskManagerUnitTest_077
 * @tc.desc: test continuous task with invalid task info.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_077, TestSize.Level2)
{
    auto invalidTaskInfo4 = std::make_shared<ContinuousTaskCallbackInfo>(
        BGMODE_AUDIO_PLAYBACK_ID, 1000, 1000, "");
    bgContinuousTaskMgr_->NotifySubscribersTaskStart(invalidTaskInfo4);
    bgContinuousTaskMgr_->NotifySubscribersTaskUpdate(invalidTaskInfo4);
    bgContinuousTaskMgr_->NotifySubscribersTaskCancel(invalidTaskInfo4);
    EXPECT_FALSE(BackgroundTaskObserver::GetInstance().CheckContinuousTaskInfo(invalidTaskInfo4));
}
 
/**
 * @tc.name: BgTaskManagerUnitTest_078
 * @tc.desc: test continuous task with invalid task info.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_078, TestSize.Level2)
{
    auto invalidTaskInfo5 = std::make_shared<ContinuousTaskCallbackInfo>(
        0, 1000, 1000, "abilityName");
    bgContinuousTaskMgr_->NotifySubscribersTaskStart(invalidTaskInfo5);
    bgContinuousTaskMgr_->NotifySubscribersTaskUpdate(invalidTaskInfo5);
    bgContinuousTaskMgr_->NotifySubscribersTaskCancel(invalidTaskInfo5);
    EXPECT_FALSE(BackgroundTaskObserver::GetInstance().CheckContinuousTaskInfo(invalidTaskInfo5));
}
 
/**
 * @tc.name: BgTaskManagerUnitTest_079
 * @tc.desc: test continuous task with invalid task info.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_079, TestSize.Level2)
{
    auto invalidTaskInfo6 = std::make_shared<ContinuousTaskCallbackInfo>(
        100, 1000, 1000, "abilityName");
    bgContinuousTaskMgr_->NotifySubscribersTaskStart(invalidTaskInfo6);
    bgContinuousTaskMgr_->NotifySubscribersTaskUpdate(invalidTaskInfo6);
    bgContinuousTaskMgr_->NotifySubscribersTaskCancel(invalidTaskInfo6);
    EXPECT_FALSE(BackgroundTaskObserver::GetInstance().CheckContinuousTaskInfo(invalidTaskInfo6));
}

/**
 * @tc.name: StartBackgroundRunningInner_Test_001
 * @tc.desc: Test StartBackgroundRunningInner with valid parameters.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, StartBackgroundRunningInner_Test_001, TestSize.Level1)
{
    auto taskRecord = CreateTestTaskRecord(10001, "com.test.bundle", "EntryAbility",
        static_cast<uint32_t>(BackgroundMode::AUDIO_PLAYBACK));

    ErrCode result = bgContinuousTaskMgr_->StartBackgroundRunningInner(taskRecord);

    EXPECT_EQ(result, ERR_BGMODE_NULL_OR_TYPE_ERR);
}

/**
 * @tc.name: StartBackgroundRunningInner_Test_002
 * @tc.desc: Test StartBackgroundRunningInner with empty bundleName.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, StartBackgroundRunningInner_Test_002, TestSize.Level1)
{
    auto taskRecord = CreateTestTaskRecord(10001, "", "EntryAbility",
        static_cast<uint32_t>(BackgroundMode::AUDIO_PLAYBACK));

    ErrCode result = bgContinuousTaskMgr_->StartBackgroundRunningInner(taskRecord);

    EXPECT_EQ(result, ERR_BGMODE_NULL_OR_TYPE_ERR);
}

/**
 * @tc.name: StartBackgroundRunningInner_Test_003
 * @tc.desc: Test StartBackgroundRunningInner with webview task.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, StartBackgroundRunningInner_Test_003, TestSize.Level1)
{
    auto taskRecord = CreateTestTaskRecord(10001, "com.test.bundle", "EntryAbility",
        static_cast<uint32_t>(BackgroundMode::AUDIO_PLAYBACK));
    taskRecord->isFromWebview_ = true;

    ErrCode result = bgContinuousTaskMgr_->StartBackgroundRunningInner(taskRecord);

    EXPECT_EQ(result, ERR_OK);
}

/**
 * @tc.name: BgTaskManagerUnitTest_080
 * @tc.desc: test SuspendContinuousTask with no callback.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_080, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->bgTaskSubscribers_.clear();
 
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->bgModeId_ = TEST_NUM_ONE;
    continuousTaskRecord->suspendState_ = false;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
    bgContinuousTaskMgr_->SuspendContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, 4, "key1", true);
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"]->isStandbySuspend_, false);
}
 
/**
 * @tc.name: BgTaskManagerUnitTest_081
 * @tc.desc: test SuspendContinuousTask with callback registered.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_081, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->bgTaskSubscribers_.clear();
 
    TestBackgroundTaskSubscriber subscriber = TestBackgroundTaskSubscriber();
    auto info = std::make_shared<SubscriberInfo>(subscriber.GetImpl(), TEST_NUM_ONE, TEST_NUM_ONE, true, 2);
    bgContinuousTaskMgr_->bgTaskSubscribers_.emplace_back(info);
 
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->bgModeId_ = TEST_NUM_ONE;
    continuousTaskRecord->suspendState_ = true;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
    bgContinuousTaskMgr_->SuspendContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, 4, "key1", true);
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"]->isStandbySuspend_, false);
 
    continuousTaskRecord->suspendState_ = false;
    bgContinuousTaskMgr_->SuspendContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, 4, "key1", true);
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"]->isStandbySuspend_, true);
 
    bgContinuousTaskMgr_->SuspendContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, 4, "key1", false);
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"]->suspendState_, true);
}
 
/**
 * @tc.name: BgTaskManagerUnitTest_082
 * @tc.desc: test SuspendContinuousTask with isStandby false.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_082, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->bgTaskSubscribers_.clear();
 
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->bgModeId_ = TEST_NUM_ONE;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
 
    bgContinuousTaskMgr_->SuspendContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, 4, "key1", false);
    EXPECT_TRUE(bgContinuousTaskMgr_->continuousTaskInfosMap_.empty());
}
 
/**
 * @tc.name: BgTaskManagerUnitTest_083
 * @tc.desc: test ActiveContinuousTask with isStandby false.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_083, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->bgTaskSubscribers_.clear();
 
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->bgModeId_ = TEST_NUM_ONE;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
 
    bgContinuousTaskMgr_->ActiveContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, "key1", false);
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"]->isStandby_, false);
}
 
/**
 * @tc.name: BgTaskManagerUnitTest_084
 * @tc.desc: test ActiveContinuousTask with isStandby true.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, BgTaskManagerUnitTest_084, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->bgTaskSubscribers_.clear();
 
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = TEST_NUM_ONE;
    continuousTaskRecord->bgModeId_ = TEST_NUM_ONE;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord;
 
    bgContinuousTaskMgr_->ActiveContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, "key1", true);
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"]->isStandby_, false);
 
    TestBackgroundTaskSubscriber subscriber = TestBackgroundTaskSubscriber();
    auto info = std::make_shared<SubscriberInfo>(subscriber.GetImpl(), TEST_NUM_ONE, TEST_NUM_ONE, true, 4);
    bgContinuousTaskMgr_->bgTaskSubscribers_.emplace_back(info);
    bgContinuousTaskMgr_->ActiveContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, "key1", true);
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"]->isStandby_, false);
 
    continuousTaskRecord->isStandbySuspend_ = true;
    bgContinuousTaskMgr_->ActiveContinuousTask(TEST_NUM_ONE, TEST_NUM_ONE, "key1", true);
    EXPECT_EQ(bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"]->isStandby_, true);
}

/**
 * @tc.name: DumpGetTask_001
 * @tc.desc: test BgContinuousTaskDumper class.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, DumpGetTask_001, TestSize.Level3)
{
    std::vector<std::string> dumpOption;
    std::vector<std::string> dumpInfo;
    BgContinuousTaskDumper::GetInstance()->DumpGetTask(dumpOption, dumpInfo);
    EXPECT_EQ(dumpInfo.size(), 1);

    dumpOption.clear();
    dumpInfo.clear();
    dumpOption.emplace_back("-a");
    dumpOption.emplace_back("-C");
    dumpOption.emplace_back("-1");
    BgContinuousTaskDumper::GetInstance()->DumpGetTask(dumpOption, dumpInfo);
    EXPECT_EQ(dumpInfo.size(), 1);
    
    dumpOption.clear();
    dumpInfo.clear();
    dumpOption.emplace_back("-a");
    dumpOption.emplace_back("-C");
    dumpOption.emplace_back("1");
    bgContinuousTaskMgr_->isSysReady_.store(false);
    BgContinuousTaskDumper::GetInstance()->DumpGetTask(dumpOption, dumpInfo);
    EXPECT_EQ(dumpInfo.size(), 1);

    dumpOption.clear();
    dumpInfo.clear();
    dumpOption.emplace_back("-a");
    dumpOption.emplace_back("-C");
    dumpOption.emplace_back("1");
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    BgContinuousTaskDumper::GetInstance()->DumpGetTask(dumpOption, dumpInfo);
    EXPECT_EQ(dumpInfo.size(), 1);

    dumpOption.clear();
    dumpInfo.clear();
    dumpOption.emplace_back("-a");
    dumpOption.emplace_back("-C");
    dumpOption.emplace_back("1");
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord1 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord1->uid_ = TEST_NUM_ONE;
    continuousTaskRecord1->bgModeId_ = TEST_NUM_TWO;
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord2 = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord2->uid_ = TEST_NUM_ONE;
    continuousTaskRecord2->bgModeId_ = TEST_NUM_THREE;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = continuousTaskRecord1;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key2"] = continuousTaskRecord2;
    BgContinuousTaskDumper::GetInstance()->DumpGetTask(dumpOption, dumpInfo);
    EXPECT_EQ(dumpInfo.size(), 2);
}

/**
 * @tc.name: DebugContinuousTask_001
 * @tc.desc: test BgContinuousTaskDumper class.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, DebugContinuousTask_001, TestSize.Level3)
{
    std::vector<std::string> dumpOption;
    std::vector<std::string> dumpInfo;
    BgContinuousTaskDumper::GetInstance()->DebugContinuousTask(dumpOption, dumpInfo);
    EXPECT_EQ(dumpInfo.size(), 1);

    dumpOption.clear();
    dumpInfo.clear();
    dumpOption.emplace_back("-a");
    dumpOption.emplace_back("-C");
    dumpOption.emplace_back("DEMO");
    dumpOption.emplace_back("apply");
    BgContinuousTaskDumper::GetInstance()->DebugContinuousTask(dumpOption, dumpInfo);
    EXPECT_EQ(dumpInfo.size(), 1);
    
    dumpOption.clear();
    dumpInfo.clear();
    dumpOption.emplace_back("-a");
    dumpOption.emplace_back("-C");
    dumpOption.emplace_back("WORKOUT");
    dumpOption.emplace_back("DEMO");
    BgContinuousTaskDumper::GetInstance()->DebugContinuousTask(dumpOption, dumpInfo);
    EXPECT_EQ(dumpInfo.size(), 1);

    dumpOption.clear();
    dumpInfo.clear();
    dumpOption.emplace_back("-a");
    dumpOption.emplace_back("-C");
    dumpOption.emplace_back("WORKOUT");
    dumpOption.emplace_back("apply");
    dumpOption.emplace_back("1");
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    BgContinuousTaskDumper::GetInstance()->DebugContinuousTask(dumpOption, dumpInfo);
    EXPECT_EQ(dumpInfo.size(), 1);
}

/**
 * @tc.name: InitSubNotificationRecord_001
 * @tc.desc: test InitSubNotificationRecord.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, InitSubNotificationRecord_001, TestSize.Level1)
{
    auto ret = bgContinuousTaskMgr_->InitSubNotificationRecord(nullptr, nullptr);
    EXPECT_FALSE(ret);

    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->bgModeIds_.push_back(1);
    record->bgModeIds_.push_back(2);
    record->bgModeIds_.push_back(4);
    record->bgSubModeIds_.push_back(1);
    record->bgSubModeIds_.push_back(1);
    record->bgSubModeIds_.push_back(1);
    ret = bgContinuousTaskMgr_->InitSubNotificationRecord(record, nullptr);
    EXPECT_FALSE(ret);

    std::shared_ptr<ContinuousTaskRecord> subRecord = std::make_shared<ContinuousTaskRecord>();
    ret = bgContinuousTaskMgr_->InitSubNotificationRecord(record, subRecord);
    EXPECT_TRUE(ret);
}

/**
 * @tc.name: UpdateDataTransferProgress_001
 * @tc.desc: test UpdateDataTransferProgress with invalid taskId.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, UpdateDataTransferProgress_001, TestSize.Level1)
{
    sptr<DataTransferProgress> progress = new (std::nothrow) DataTransferProgress();
    progress->SetContinuousTaskId(-1);
    auto progressInfo = std::make_shared<ProgressInfo>();
    progressInfo->SetTitle("test");
    progress->SetProgressInfo(progressInfo);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->UpdateDataTransferProgress(progress),
        (int32_t)ERR_BGTASK_CONTINUOUS_PROGRESS_INFO_INVALID);
}

/**
 * @tc.name: UpdateDataTransferProgress_002
 * @tc.desc: test UpdateDataTransferProgress with null progressInfo.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, UpdateDataTransferProgress_002, TestSize.Level1)
{
    sptr<DataTransferProgress> progress = new (std::nothrow) DataTransferProgress();
    progress->SetContinuousTaskId(1);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->UpdateDataTransferProgress(progress),
        (int32_t)ERR_BGTASK_CONTINUOUS_PROGRESS_INFO_INVALID);
}

/**
 * @tc.name: UpdateDataTransferProgress_003
 * @tc.desc: test UpdateDataTransferProgress when task not exist.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, UpdateDataTransferProgress_003, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    sptr<DataTransferProgress> progress = new (std::nothrow) DataTransferProgress();
    progress->SetContinuousTaskId(1);
    auto progressInfo = std::make_shared<ProgressInfo>();
    progressInfo->SetTitle("download");
    progress->SetProgressInfo(progressInfo);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->UpdateDataTransferProgress(progress),
        (int32_t)ERR_BGTASK_OBJECT_NOT_EXIST);
}

/**
 * @tc.name: UpdateDataTransferProgress_004
 * @tc.desc: test UpdateDataTransferProgress when task is not DATA_TRANSFER mode.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, UpdateDataTransferProgress_004, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {2}, 1);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_OK);

    int32_t taskId = -1;
    for (auto &iter : bgContinuousTaskMgr_->continuousTaskInfosMap_) {
        taskId = iter.second->continuousTaskId_;
    }
    EXPECT_NE(taskId, -1);

    sptr<DataTransferProgress> progress = new (std::nothrow) DataTransferProgress();
    progress->SetContinuousTaskId(taskId);
    auto progressInfo = std::make_shared<ProgressInfo>();
    progressInfo->SetTitle("download");
    progress->SetProgressInfo(progressInfo);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->UpdateDataTransferProgress(progress),
        (int32_t)ERR_BGTASK_CONTINUOUS_NOT_DATA_TRANSFER);
}

/**
 * @tc.name: UpdateDataTransferProgress_005
 * @tc.desc: test UpdateDataTransferProgress with valid DATA_TRANSFER task.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, UpdateDataTransferProgress_005, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {1}, 1);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_OK);

    int32_t taskId = -1;
    std::shared_ptr<ContinuousTaskRecord> record;
    for (auto &iter : bgContinuousTaskMgr_->continuousTaskInfosMap_) {
        taskId = iter.second->continuousTaskId_;
        record = iter.second;
    }
    EXPECT_NE(taskId, -1);
    EXPECT_EQ(record->progressInfo_, nullptr);

    sptr<DataTransferProgress> progress = new (std::nothrow) DataTransferProgress();
    progress->SetContinuousTaskId(taskId);
    auto progressInfo = std::make_shared<ProgressInfo>();
    progressInfo->SetTitle("downloading");
    progressInfo->SetFileName("video.mp4");
    progressInfo->SetProgressValue(50);
    progressInfo->SetIsMute(true);
    progress->SetProgressInfo(progressInfo);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->UpdateDataTransferProgress(progress), (int32_t)ERR_OK);

    EXPECT_EQ(record->progressInfo_->GetTitle(), "downloading");
    EXPECT_EQ(record->progressInfo_->GetProgressValue(), 50);
    EXPECT_TRUE(record->progressInfo_->IsMute());
}

/**
 * @tc.name: UpdateDataTransferProgress_006
 * @tc.desc: test UpdateDataTransferProgress update progressInfo twice.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, UpdateDataTransferProgress_006, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {1}, 1);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_OK);

    int32_t taskId = -1;
    std::shared_ptr<ContinuousTaskRecord> record;
    for (auto &iter : bgContinuousTaskMgr_->continuousTaskInfosMap_) {
        taskId = iter.second->continuousTaskId_;
        record = iter.second;
    }
    EXPECT_NE(taskId, -1);

    sptr<DataTransferProgress> progress1 = new (std::nothrow) DataTransferProgress();
    progress1->SetContinuousTaskId(taskId);
    auto info1 = std::make_shared<ProgressInfo>();
    info1->SetTitle("downloading");
    info1->SetProgressValue(30);
    info1->SetIsMute(true);
    progress1->SetProgressInfo(info1);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->UpdateDataTransferProgress(progress1), (int32_t)ERR_OK);
    EXPECT_EQ(record->progressInfo_->GetProgressValue(), 30);

    sptr<DataTransferProgress> progress2 = new (std::nothrow) DataTransferProgress();
    progress2->SetContinuousTaskId(taskId);
    auto info2 = std::make_shared<ProgressInfo>();
    info2->SetTitle("downloading");
    info2->SetProgressValue(100);
    info2->SetIsMute(false);
    progress2->SetProgressInfo(info2);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->UpdateDataTransferProgress(progress2), (int32_t)ERR_OK);
    EXPECT_EQ(record->progressInfo_->GetProgressValue(), 100);
    EXPECT_FALSE(record->progressInfo_->IsMute());
}

/**
 * @tc.name: ContinuousTaskRecord_ProgressInfo_Json_001
 * @tc.desc: test ContinuousTaskRecord JSON round-trip with progressInfo.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, ContinuousTaskRecord_ProgressInfo_Json_001, TestSize.Level1)
{
    auto record = CreateTestTaskRecord(100, "com.test", "MainAbility", 1);
    record->progressInfo_ = std::make_shared<ProgressInfo>();
    record->progressInfo_->SetTitle("downloading");
    record->progressInfo_->SetFileName("pkg.zip");
    record->progressInfo_->SetProgressValue(60);
    record->progressInfo_->SetIsMute(true);

    std::string jsonStr = record->ParseToJsonStr();
    EXPECT_NE(jsonStr.find("\"progressInfo\""), std::string::npos);

    nlohmann::json root = nlohmann::json::parse(jsonStr);
    auto readRecord = std::make_shared<ContinuousTaskRecord>();
    EXPECT_TRUE(readRecord->ParseFromJson(root));
    EXPECT_EQ(readRecord->progressInfo_->GetTitle(), "downloading");
    EXPECT_EQ(readRecord->progressInfo_->GetProgressValue(), 60);
    EXPECT_TRUE(readRecord->progressInfo_->IsMute());
}

/**
 * @tc.name: ContinuousTaskRecord_ProgressInfo_Json_002
 * @tc.desc: test ContinuousTaskRecord JSON without progressInfo.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, ContinuousTaskRecord_ProgressInfo_Json_002, TestSize.Level1)
{
    auto record = CreateTestTaskRecord(100, "com.test", "MainAbility", 1);
    EXPECT_EQ(record->progressInfo_, nullptr);

    std::string jsonStr = record->ParseToJsonStr();
    EXPECT_EQ(jsonStr.find("\"progressInfo\""), std::string::npos);

    nlohmann::json root = nlohmann::json::parse(jsonStr);
    auto readRecord = std::make_shared<ContinuousTaskRecord>();
    EXPECT_TRUE(readRecord->ParseFromJson(root));
    EXPECT_EQ(readRecord->progressInfo_, nullptr);
}

/**
 * @tc.name: UpdateDataTransferProgress_007
 * @tc.desc: test UpdateDataTransferProgress with WantAgent update.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, UpdateDataTransferProgress_007, TestSize.Level1)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam(true, 0,
        std::make_shared<AbilityRuntime::WantAgent::WantAgent>(),
        "ability1", nullptr, "Entry", true, {1}, 1);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_OK);

    int32_t taskId = -1;
    std::shared_ptr<ContinuousTaskRecord> record;
    for (auto &iter : bgContinuousTaskMgr_->continuousTaskInfosMap_) {
        taskId = iter.second->continuousTaskId_;
        record = iter.second;
    }
    EXPECT_NE(taskId, -1);

    auto newWantAgent = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    sptr<DataTransferProgress> progress = new (std::nothrow) DataTransferProgress();
    progress->SetContinuousTaskId(taskId);
    progress->SetWantAgent(newWantAgent);
    auto progressInfo = std::make_shared<ProgressInfo>();
    progressInfo->SetTitle("downloading");
    progressInfo->SetFileName("video.mp4");
    progressInfo->SetProgressValue(50);
    progress->SetProgressInfo(progressInfo);
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->UpdateDataTransferProgress(progress), (int32_t)ERR_OK);
    EXPECT_EQ(record->wantAgent_, newWantAgent);
    EXPECT_EQ(record->progressInfo_->GetProgressValue(), 50);
}

/**
 * @tc.name: SendContinuousTaskNotification_DataTransfer_001
 * @tc.desc: test SendContinuousTaskNotification with DATA_TRANSFER mode and progressInfo.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, SendContinuousTaskNotification_DataTransfer_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.appName_ = "TestApp";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(100, info);

    auto record = CreateTestTaskRecord(100, "com.test", "MainAbility", BackgroundMode::DATA_TRANSFER);
    record->isByRequestObject_ = true;
    record->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    record->progressInfo_ = std::make_shared<ProgressInfo>();
    record->progressInfo_->SetTitle("downloading");
    record->progressInfo_->SetFileName("file.zip");
    record->progressInfo_->SetProgressValue(50);
    record->progressInfo_->SetIsMute(false);

    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(record), ERR_OK);
}

/**
 * @tc.name: SendContinuousTaskNotification_DataTransfer_002
 * @tc.desc: test SendContinuousTaskNotification with DATA_TRANSFER mode, progressValue=100 and mute=true.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, SendContinuousTaskNotification_DataTransfer_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.appName_ = "TestApp";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(100, info);

    auto record = CreateTestTaskRecord(100, "com.test", "MainAbility", BackgroundMode::DATA_TRANSFER);
    record->isByRequestObject_ = true;
    record->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    record->progressInfo_ = std::make_shared<ProgressInfo>();
    record->progressInfo_->SetTitle("complete");
    record->progressInfo_->SetFileName("file.zip");
    record->progressInfo_->SetProgressValue(100);
    record->progressInfo_->SetIsMute(true);

    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(record), ERR_OK);
}

/**
 * @tc.name: SendContinuousTaskNotification_DataTransfer_003
 * @tc.desc: test SendContinuousTaskNotification with DATA_TRANSFER mode and progressValue default (-1).
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, SendContinuousTaskNotification_DataTransfer_003, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.appName_ = "TestApp";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(100, info);

    auto record = CreateTestTaskRecord(100, "com.test", "MainAbility", BackgroundMode::DATA_TRANSFER);
    record->isByRequestObject_ = true;
    record->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    record->progressInfo_ = std::make_shared<ProgressInfo>();
    record->progressInfo_->SetTitle("default");
    record->progressInfo_->SetFileName("file.zip");
    // progressValue defaults to -1

    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(record), ERR_OK);
}

/**
 * @tc.name: SendContinuousTaskNotification_DataTransfer_004
 * @tc.desc: test SendContinuousTaskNotification with DATA_TRANSFER mode without progressInfo.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, SendContinuousTaskNotification_DataTransfer_004, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.appName_ = "TestApp";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(100, info);

    auto record = CreateTestTaskRecord(100, "com.test", "MainAbility", BackgroundMode::DATA_TRANSFER);
    record->isByRequestObject_ = true;
    record->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    EXPECT_EQ(record->progressInfo_, nullptr);

    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(record), ERR_OK);
}

/**
 * @tc.name: SendContinuousTaskNotification_NonDataTransfer_001
 * @tc.desc: test SendContinuousTaskNotification with non-DATA_TRANSFER mode (no progressInfo path).
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, SendContinuousTaskNotification_NonDataTransfer_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.appName_ = "TestApp";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(100, info);

    auto record = CreateTestTaskRecord(100, "com.test", "MainAbility", 2);
    record->isByRequestObject_ = true;
    record->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();

    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(record), ERR_OK);
}

/**
 * @tc.name: NeedNotification_001
 * @tc.desc: ContinuousTaskRecord test.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, NeedNotification_001, TestSize.Level1)
{
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    std::vector<uint32_t> renderPids {1};
    continuousTaskRecord->SetRenderPids(renderPids);
    EXPECT_FALSE(continuousTaskRecord->NeedNotificationForInnerApi());
    EXPECT_FALSE(continuousTaskRecord->IsFromComponent());
    continuousTaskRecord->needNotificationForInnerApi_ = true;
    continuousTaskRecord->isFromComponent_ = true;
    EXPECT_TRUE(continuousTaskRecord->NeedNotificationForInnerApi());
    EXPECT_TRUE(continuousTaskRecord->IsFromComponent());
    EXPECT_EQ(continuousTaskRecord->GetRenderPids().size(), 1);
}

/**
 * @tc.name: SetCachedBundleInfo_InnerApiComponent_001
 * @tc.desc: test SetCachedBundleInfo with needNotificationForInnerApi and isFromComponent when abilityBgMode is empty.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, SetCachedBundleInfo_InnerApiComponent_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = 1;
    continuousTaskRecord->userId_ = 1;
    continuousTaskRecord->bundleName_ = "empty-info";
    continuousTaskRecord->abilityName_ = "TestAbility";
    // needNotificationForInnerApi_=false, isFromComponent_=false, empty abilities should fail
    EXPECT_FALSE(bgContinuousTaskMgr_->SetCachedBundleInfo(continuousTaskRecord));

    // needNotificationForInnerApi_=true but isFromComponent_=false, should still fail
    continuousTaskRecord->needNotificationForInnerApi_ = true;
    continuousTaskRecord->isFromComponent_ = false;
    EXPECT_FALSE(bgContinuousTaskMgr_->SetCachedBundleInfo(continuousTaskRecord));

    // needNotificationForInnerApi_=false but isFromComponent_=true, should still fail
    continuousTaskRecord->needNotificationForInnerApi_ = false;
    continuousTaskRecord->isFromComponent_ = true;
    EXPECT_FALSE(bgContinuousTaskMgr_->SetCachedBundleInfo(continuousTaskRecord));

    // both true, should succeed even with empty abilityInfos
    continuousTaskRecord->needNotificationForInnerApi_ = true;
    continuousTaskRecord->isFromComponent_ = true;
    EXPECT_TRUE(bgContinuousTaskMgr_->SetCachedBundleInfo(continuousTaskRecord));
    EXPECT_EQ(bgContinuousTaskMgr_->cachedBundleInfos_.count(1), 1u);
    EXPECT_EQ(bgContinuousTaskMgr_->cachedBundleInfos_[1].abilityBgMode_.count("TestAbility"), 1u);
    EXPECT_EQ(bgContinuousTaskMgr_->cachedBundleInfos_[1].abilityBgMode_["TestAbility"],
        static_cast<uint32_t>(BackgroundMode::AUDIO_PLAYBACK));
}

/**
 * @tc.name: SetCachedBundleInfo_InnerApiComponent_002
 * @tc.desc: test SetCachedBundleInfo with needNotificationForInnerApi and valid bundle.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, SetCachedBundleInfo_InnerApiComponent_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    std::shared_ptr<ContinuousTaskRecord> continuousTaskRecord = std::make_shared<ContinuousTaskRecord>();
    continuousTaskRecord->uid_ = 1;
    continuousTaskRecord->userId_ = 1;
    continuousTaskRecord->bundleName_ = "valid";
    continuousTaskRecord->abilityName_ = "TestAbility";
    // valid bundle with abilities, needNotificationForInnerApi/isFromComponent not needed
    EXPECT_TRUE(bgContinuousTaskMgr_->SetCachedBundleInfo(continuousTaskRecord));
    EXPECT_NE(bgContinuousTaskMgr_->cachedBundleInfos_[1].abilityBgMode_.size(), 0u);
}

/**
 * @tc.name: SendContinuousTaskNotification_InnerApiComponent_001
 * @tc.desc: test SendContinuousTaskNotification with NeedNotificationForInnerApi and IsFromComponent.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, SendContinuousTaskNotification_InnerApiComponent_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["abilityName"] = 2;
    info.appName_ = "appName";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(100, info);

    auto record = CreateTestTaskRecord(100, "com.test", "MainAbility", BackgroundMode::AUDIO_PLAYBACK);
    record->isNewApi_ = true;
    record->isByRequestObject_ = true;
    record->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();

    // Neither needNotificationForInnerApi nor isFromComponent, should use record's wantAgent
    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(record), ERR_OK);

    // needNotificationForInnerApi=true but isFromComponent=false, should still use record's wantAgent
    record->needNotificationForInnerApi_ = true;
    record->isFromComponent_ = false;
    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(record), ERR_OK);

    // both true, should use CreateStartAbilityWantAgent path
    record->needNotificationForInnerApi_ = true;
    record->isFromComponent_ = true;
    EXPECT_EQ(bgContinuousTaskMgr_->SendContinuousTaskNotification(record), ERR_OK);
}

/**
 * @tc.name: StartContinuousTask_001
 * @tc.desc: Test StartContinuousTask with nullptr param.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, StartContinuousTask_001, TestSize.Level1)
{
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartContinuousTask(nullptr),
        (int32_t)ERR_BGTASK_CHECK_TASK_PARAM);
}

/**
 * @tc.name: StartContinuousTask_002
 * @tc.desc: Test StartContinuousTask with valid params, check continuousTaskId is set.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, StartContinuousTask_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam();
    EXPECT_NE(taskParam, nullptr);
    taskParam->appName_ = "Entry";
    taskParam->isNewApi_ = true;
    taskParam->abilityId_ = 1;
    taskParam->abilityName_ = "ability1";
    taskParam->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    taskParam->bgModeId_ = 4;
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartContinuousTask(taskParam), (int32_t)ERR_OK);
    EXPECT_GE(taskParam->continuousTaskId_, 0);
}

/**
 * @tc.name: StartContinuousTask_003
 * @tc.desc: Test StartContinuousTask with progressInfo and DATA_TRANSFER mode (progressInfo effective).
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, StartContinuousTask_003, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam();
    EXPECT_NE(taskParam, nullptr);
    taskParam->appName_ = "Entry";
    taskParam->isNewApi_ = true;
    taskParam->abilityId_ = 1;
    taskParam->abilityName_ = "ability1";
    taskParam->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    taskParam->bgModeId_ = 1; // DATA_TRANSFER
    taskParam->progressInfo_ = std::make_shared<ProgressInfo>();
    taskParam->progressInfo_->SetTitle("test_download");
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartContinuousTask(taskParam), (int32_t)ERR_OK);
    EXPECT_GE(taskParam->continuousTaskId_, 0);
}

/**
 * @tc.name: StartBackgroundRunning_ProgressInfoIgnore_001
 * @tc.desc: Test StartBackgroundRunning silently ignores non-null progressInfo (field not effective, no error).
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, StartBackgroundRunning_ProgressInfoIgnore_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam();
    EXPECT_NE(taskParam, nullptr);
    taskParam->appName_ = "Entry";
    taskParam->isNewApi_ = true;
    taskParam->abilityId_ = 1;
    taskParam->abilityName_ = "ability1";
    taskParam->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    taskParam->bgModeId_ = 1; // DATA_TRANSFER
    taskParam->progressInfo_ = std::make_shared<ProgressInfo>();
    taskParam->progressInfo_->SetTitle("test_download");
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_OK);
}

/**
 * @tc.name: StartBackgroundRunning_ProgressInfoIgnore_002
 * @tc.desc: Test StartBackgroundRunning with null progressInfo still works.
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, StartBackgroundRunning_ProgressInfoIgnore_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam();
    EXPECT_NE(taskParam, nullptr);
    taskParam->appName_ = "Entry";
    taskParam->isNewApi_ = true;
    taskParam->abilityId_ = 1;
    taskParam->abilityName_ = "ability1";
    taskParam->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    taskParam->bgModeId_ = 4;
    taskParam->progressInfo_ = nullptr;
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartBackgroundRunning(taskParam), (int32_t)ERR_OK);
}

/**
 * @tc.name: StartContinuousTask_004
 * @tc.desc: Test StartContinuousTask with progressInfo but non-DATA_TRANSFER mode (progressInfo silently ignored).
 * @tc.type: FUNC
 */
HWTEST_F(BgContinuousTaskMgrTest, StartContinuousTask_004, TestSize.Level1)
{
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
    CachedBundleInfo info = CachedBundleInfo();
    info.abilityBgMode_["ability1"] = CONFIGURE_ALL_MODES;
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(1, info);

    sptr<ContinuousTaskParam> taskParam = new (std::nothrow) ContinuousTaskParam();
    EXPECT_NE(taskParam, nullptr);
    taskParam->appName_ = "Entry";
    taskParam->isNewApi_ = true;
    taskParam->abilityId_ = 1;
    taskParam->abilityName_ = "ability1";
    taskParam->wantAgent_ = std::make_shared<AbilityRuntime::WantAgent::WantAgent>();
    taskParam->bgModeId_ = 4; // non-DATA_TRANSFER
    taskParam->progressInfo_ = std::make_shared<ProgressInfo>();
    taskParam->progressInfo_->SetTitle("test_download");
    EXPECT_EQ((int32_t)bgContinuousTaskMgr_->StartContinuousTask(taskParam), (int32_t)ERR_OK);
    EXPECT_GE(taskParam->continuousTaskId_, 0);
}

/**
 * @tc.name: CheckLiveViewInfo_003
 * @tc.desc: CheckLiveViewInfo PROGRESS only with DATA_TRANSFER + isByStartContinuousTask_ + progressInfo.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckLiveViewInfo_003, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    int32_t uid = 200;

    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    record->isByStartContinuousTask_ = true;
    record->progressInfo_ = std::make_shared<ProgressInfo>();
    record->progressInfo_->SetTitle("test_download");
    record->bgModeIds_ = {BackgroundMode::DATA_TRANSFER};

    // PROGRESS only + DATA_TRANSFER + isByStartContinuousTask_ + progressInfo -> suppressed
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "PROGRESS");
    EXPECT_TRUE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));

    // PROGRESS only + DATA_TRANSFER + isByStartContinuousTask_ but no progressInfo -> NOT suppressed
    record->progressInfo_ = nullptr;
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "PROGRESS");
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));

    // PROGRESS only + DATA_TRANSFER but isByStartContinuousTask_=false -> NOT suppressed
    record->progressInfo_ = std::make_shared<ProgressInfo>();
    record->isByStartContinuousTask_ = false;
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "PROGRESS");
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));

    // PROGRESS only + DATA_TRANSFER + isByStartContinuousTask_ + progressInfo + LOCATION -> NOT suppressed
    record->isByStartContinuousTask_ = true;
    record->bgModeIds_ = {BackgroundMode::DATA_TRANSFER, BackgroundMode::LOCATION};
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "PROGRESS");
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));

    bgContinuousTaskMgr_->liveViewInfo_.clear();
}

/**
 * @tc.name: CheckLiveViewInfo_004
 * @tc.desc: CheckLiveViewInfo NAVIGATION + PROGRESS both events.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckLiveViewInfo_004, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    int32_t uid = 300;

    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    record->isByStartContinuousTask_ = true;
    record->progressInfo_ = std::make_shared<ProgressInfo>();
    record->progressInfo_->SetTitle("test_download");

    // NAVIGATION + PROGRESS + LOCATION -> suppressed
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "NAVIGATION");
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "PROGRESS");
    record->bgModeIds_ = {BackgroundMode::DATA_TRANSFER, BackgroundMode::LOCATION};
    EXPECT_TRUE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));

    // NAVIGATION + PROGRESS + AUDIO_RECORDING -> NOT suppressed
    record->bgModeIds_ = {BackgroundMode::DATA_TRANSFER, BackgroundMode::AUDIO_RECORDING};
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));

    // NAVIGATION + PROGRESS + VOIP -> NOT suppressed
    record->bgModeIds_ = {BackgroundMode::DATA_TRANSFER, BackgroundMode::VOIP};
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));

    // NAVIGATION + PROGRESS + DATA_TRANSFER (isByStartContinuousTask_ + progressInfo) -> suppressed
    record->bgModeIds_ = {BackgroundMode::DATA_TRANSFER};
    EXPECT_TRUE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));

    // NAVIGATION + PROGRESS + DATA_TRANSFER but no progressInfo -> NOT suppressed
    record->progressInfo_ = nullptr;
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckLiveViewInfo(record));

    bgContinuousTaskMgr_->liveViewInfo_.clear();
}

/**
 * @tc.name: CheckLiveViewInfo_005
 * @tc.desc: CheckLiveViewInfo NAVIGATION + PROGRESS both events, subRecord scenario.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckLiveViewInfo_005, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    int32_t uid = 400;

    // Simulate subRecord with only LOCATION (sub notification record)
    std::shared_ptr<ContinuousTaskRecord> subRecord = std::make_shared<ContinuousTaskRecord>();
    subRecord->uid_ = uid;
    subRecord->isByStartContinuousTask_ = true;
    subRecord->bgModeIds_ = {BackgroundMode::LOCATION};

    // NAVIGATION + PROGRESS both set, subRecord has only LOCATION -> suppressed
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "NAVIGATION");
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "PROGRESS");
    EXPECT_TRUE(bgContinuousTaskMgr_->CheckLiveViewInfo(subRecord));

    // PROGRESS only, subRecord has only LOCATION -> NOT suppressed (no matching mode)
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "PROGRESS");
    EXPECT_FALSE(bgContinuousTaskMgr_->CheckLiveViewInfo(subRecord));

    bgContinuousTaskMgr_->liveViewInfo_.clear();
}

/**
 * @tc.name: CheckNotificationText_SkipLiveViewCheck_001
 * @tc.desc: CheckNotificationText with skipLiveViewCheck=true skips live view suppression.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckNotificationText_SkipLiveViewCheck_001, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    int32_t uid = 500;

    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    record->bgModeIds_ = {BackgroundMode::LOCATION};

    // Set NAVIGATION live view to suppress LOCATION
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "NAVIGATION");

    // skipLiveViewCheck=false (default) -> suppressed (text unchanged, ERR_OK)
    std::string notificationText;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckNotificationText(notificationText, record), ERR_OK);
    EXPECT_TRUE(notificationText.empty());

    // skipLiveViewCheck=true -> NOT suppressed, generates text
    notificationText = "";
    EXPECT_EQ(bgContinuousTaskMgr_->CheckNotificationText(notificationText, record, true), ERR_OK);
    EXPECT_FALSE(notificationText.empty());

    bgContinuousTaskMgr_->liveViewInfo_.clear();
}

/**
 * @tc.name: CheckNotificationText_SkipLiveViewCheck_002
 * @tc.desc: CheckNotificationText with skipLiveViewCheck=false still suppresses when live view active.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckNotificationText_SkipLiveViewCheck_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    int32_t uid = 600;

    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    record->isByStartContinuousTask_ = true;
    record->progressInfo_ = std::make_shared<ProgressInfo>();
    record->progressInfo_->SetTitle("test");
    record->bgModeIds_ = {BackgroundMode::DATA_TRANSFER};

    // PROGRESS live view suppresses DATA_TRANSFER with isByStartContinuousTask_
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "PROGRESS");

    // Default (skipLiveViewCheck=false) -> suppressed (text unchanged)
    std::string notificationText;
    EXPECT_EQ(bgContinuousTaskMgr_->CheckNotificationText(notificationText, record), ERR_OK);
    EXPECT_TRUE(notificationText.empty());

    // skipLiveViewCheck=true -> not suppressed
    notificationText = "";
    EXPECT_EQ(bgContinuousTaskMgr_->CheckNotificationText(notificationText, record, true), ERR_OK);
    EXPECT_FALSE(notificationText.empty());

    bgContinuousTaskMgr_->liveViewInfo_.clear();
}

/**
 * @tc.name: SendNotificationByLiveViewCancel_002
 * @tc.desc: SendNotificationByLiveViewCancelInner routes to SendLiveViewAndOtherNotification.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, SendNotificationByLiveViewCancel_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    int32_t uid = 700;

    // Case 1: isByStartContinuousTask_ + multi-mode + DATA_TRANSFER -> routes to SendLiveViewAndOtherNotification
    std::shared_ptr<ContinuousTaskRecord> record1 = std::make_shared<ContinuousTaskRecord>();
    record1->uid_ = uid;
    record1->notificationId_ = -1;
    record1->isByStartContinuousTask_ = true;
    record1->progressInfo_ = std::make_shared<ProgressInfo>();
    record1->progressInfo_->SetTitle("test");
    record1->bgModeIds_ = {BackgroundMode::DATA_TRANSFER, BackgroundMode::LOCATION};
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = record1;
    // No live view set -> CheckLiveViewInfo returns false -> should attempt to send
    bgContinuousTaskMgr_->SendNotificationByLiveViewCancel(uid);
    EXPECT_EQ(record1->GetNotificationId(), -1);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
}

/**
 * @tc.name: SendNotificationByLiveViewCancel_003
 * @tc.desc: SendNotificationByLiveViewCancelInner routes to SendContinuousTaskNotification for single mode.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, SendNotificationByLiveViewCancel_003, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    int32_t uid = 800;

    // Single mode, not isByStartContinuousTask_ -> routes to SendContinuousTaskNotification
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    record->notificationId_ = -1;
    record->isByStartContinuousTask_ = false;
    record->bgModeIds_ = {BackgroundMode::LOCATION};
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = record;
    bgContinuousTaskMgr_->SendNotificationByLiveViewCancel(uid);
    EXPECT_EQ(record->GetNotificationId(), -1);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
}

/**
 * @tc.name: CancelBgTaskNotification_002
 * @tc.desc: CancelBgTaskNotificationInner cancels sub-notification.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, CancelBgTaskNotification_002, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    int32_t uid = 900;

    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    record->notificationId_ = 100;
    record->subNotificationId_ = 200;
    record->isByStartContinuousTask_ = true;
    record->bgModeIds_ = {BackgroundMode::LOCATION};
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = record;

    // Set NAVIGATION live view to trigger suppression -> cancel notification
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "NAVIGATION");
    bgContinuousTaskMgr_->CancelBgTaskNotification(uid);

    // After cancel, notificationId should be -1 and subNotificationId should be -1
    EXPECT_EQ(record->notificationId_, -1);
    EXPECT_EQ(record->subNotificationId_, -1);

    bgContinuousTaskMgr_->liveViewInfo_.clear();
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
}

/**
 * @tc.name: CancelBgTaskNotification_003
 * @tc.desc: CancelBgTaskNotificationInner does NOT cancel sub-notification when isByStartContinuousTask_=false.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, CancelBgTaskNotification_003, TestSize.Level1)
{
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    int32_t uid = 1000;

    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    record->notificationId_ = 100;
    record->subNotificationId_ = 200;
    record->isByStartContinuousTask_ = false;
    record->bgModeIds_ = {BackgroundMode::LOCATION};
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key1"] = record;

    // Set NAVIGATION live view to trigger suppression
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "NAVIGATION");
    bgContinuousTaskMgr_->CancelBgTaskNotification(uid);

    bgContinuousTaskMgr_->liveViewInfo_.clear();
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();

    int32_t uid2 = 1;
    bgContinuousTaskMgr_->HandleReportAdjustEvent(uid2);

    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = nullptr;
    bgContinuousTaskMgr_->HandleReportAdjustEvent(uid2);

    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    std::shared_ptr<ContinuousTaskRecord> record2 = std::make_shared<ContinuousTaskRecord>();
    record2->uid_ = 1;
    record2->bgModeIds_ = {
        BackgroundMode::USB_CONNECTION
    };
    bgContinuousTaskMgr_->continuousTaskInfosMap_["key"] = record2;
    bgContinuousTaskMgr_->HandleReportAdjustEvent(uid2);
    bgContinuousTaskMgr_->ReportTaskAdjustEventByUid(uid2);

    // notificationId cancelled, but subNotificationId NOT cancelled (isByStartContinuousTask_=false)
    EXPECT_EQ(record->notificationId_, -1);
    EXPECT_EQ(record->subNotificationId_, 200);

    bgContinuousTaskMgr_->liveViewInfo_.clear();
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
}

/**
 * @tc.name: ContinuousTaskRecord_IsByStartContinuousTask_Persist
 * @tc.desc: Test isByStartContinuousTask_ field JSON serialization/deserialization.
 * @tc.type: FUNC
 * @tc.require: issueIBOIHY
 */
HWTEST_F(BgContinuousTaskMgrTest, ContinuousTaskRecord_IsByStartContinuousTask_Persist, TestSize.Level1)
{
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = 1100;
    record->bundleName_ = "com.test.app";
    record->abilityName_ = "MainAbility";
    record->bgModeId_ = BackgroundMode::DATA_TRANSFER;
    record->bgModeIds_ = {BackgroundMode::DATA_TRANSFER};
    record->isByStartContinuousTask_ = true;

    // Serialize to JSON
    std::string jsonStr = record->ParseToJsonStr();
    EXPECT_FALSE(jsonStr.empty());
    EXPECT_NE(jsonStr.find("isByStartContinuousTask"), std::string::npos);

    // Deserialize from JSON
    nlohmann::json root = nlohmann::json::parse(jsonStr);
    std::shared_ptr<ContinuousTaskRecord> restored = std::make_shared<ContinuousTaskRecord>();
    EXPECT_TRUE(restored->ParseFromJson(root));
    EXPECT_TRUE(restored->isByStartContinuousTask_);

    // Test with isByStartContinuousTask_ = false
    record->isByStartContinuousTask_ = false;
    jsonStr = record->ParseToJsonStr();
    root = nlohmann::json::parse(jsonStr);
    restored = std::make_shared<ContinuousTaskRecord>();
    EXPECT_TRUE(restored->ParseFromJson(root));
    EXPECT_FALSE(restored->isByStartContinuousTask_);
}

/**
 * @tc.name: HasContinuousTaskByUid_001
 * @tc.desc: test HasContinuousTaskByUid with existing and absent uid.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, HasContinuousTaskByUid_001, TestSize.Level2)
{
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
    auto record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = 1001;
    bgContinuousTaskMgr_->continuousTaskInfosMap_["1001_ability_1"] = record;

    bool hasTask = false;
    EXPECT_EQ(bgContinuousTaskMgr_->HasContinuousTaskByUid(1001, hasTask), ERR_OK);
    EXPECT_TRUE(hasTask);

    hasTask = true;
    EXPECT_EQ(bgContinuousTaskMgr_->HasContinuousTaskByUid(2002, hasTask), ERR_OK);
    EXPECT_FALSE(hasTask);
    bgContinuousTaskMgr_->continuousTaskInfosMap_.clear();
}

/**
 * @tc.name: HasContinuousTaskByUid_002
 * @tc.desc: test HasContinuousTaskByUid with invalid uid.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, HasContinuousTaskByUid_002, TestSize.Level2)
{
    bool hasTask = true;
    EXPECT_EQ(bgContinuousTaskMgr_->HasContinuousTaskByUid(0, hasTask), ERR_BGTASK_INVALID_PARAM);
    EXPECT_FALSE(hasTask);
    hasTask = true;
    EXPECT_EQ(bgContinuousTaskMgr_->HasContinuousTaskByUid(-1, hasTask), ERR_BGTASK_INVALID_PARAM);
    EXPECT_FALSE(hasTask);
}

/**
 * @tc.name: CheckTaskAuthResult_001
 * @tc.desc: test CheckTaskAuthResult when sys is not ready and auth record not applied.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckTaskAuthResult_001, TestSize.Level1)
{
    // Given: manager is not ready
    bgContinuousTaskMgr_->isSysReady_.store(false);
    // When: check task auth result
    auto ret = bgContinuousTaskMgr_->CheckTaskAuthResult("bundleName", 100, 0);
    // Then: return sys not ready
    EXPECT_EQ(ret, ERR_BGTASK_SYS_NOT_READY);

    // Given: manager is ready but no banner notification record applied
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    // When: check task auth result
    ret = bgContinuousTaskMgr_->CheckTaskAuthResult("bundleName", 100, 0);
    // Then: return not apply auth record
    EXPECT_EQ(ret, ERR_BGTASK_CONTINUOUS_NOT_APPLY_AUTH_RECORD);
}

/**
 * @tc.name: CheckTaskAuthResult_002
 * @tc.desc: test CheckTaskAuthResult with granted, denied and mismatched auth record.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, CheckTaskAuthResult_002, TestSize.Level1)
{
    // Given: manager is ready and a granted auth record exists
    bgContinuousTaskMgr_->isSysReady_.store(true);
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    std::shared_ptr<BannerNotificationRecord> bannerNotification = std::make_shared<BannerNotificationRecord>();
    bannerNotification->SetBundleName("bundleName");
    bannerNotification->SetUserId(100);
    bannerNotification->SetAppIndex(0);
    bannerNotification->SetAuthResult(UserAuthResult::GRANTED_ALWAYS);
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace("default", bannerNotification);

    // When: check auth result of the granted record
    auto ret = bgContinuousTaskMgr_->CheckTaskAuthResult("bundleName", 100, 0);
    // Then: auth result is ok
    EXPECT_EQ(ret, ERR_OK);

    // When: check auth result of a mismatched appIndex
    ret = bgContinuousTaskMgr_->CheckTaskAuthResult("bundleName", 100, 1);
    // Then: return not apply auth record
    EXPECT_EQ(ret, ERR_BGTASK_CONTINUOUS_NOT_APPLY_AUTH_RECORD);

    // Given: auth record is denied
    bannerNotification->SetAuthResult(UserAuthResult::DENIED);
    // When: check auth result of the denied record
    ret = bgContinuousTaskMgr_->CheckTaskAuthResult("bundleName", 100, 0);
    // Then: auth is not permitted
    EXPECT_EQ(ret, ERR_BGTASK_CONTINUOUS_AUTH_NOT_PERMITTED);

    // Given: no auth record exists
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    // When: check auth result without record
    ret = bgContinuousTaskMgr_->CheckTaskAuthResult("bundleName", 100, 0);
    // Then: return not apply auth record
    EXPECT_EQ(ret, ERR_BGTASK_CONTINUOUS_NOT_APPLY_AUTH_RECORD);
}

/**
 * @tc.name: HandleAuthExpiredCallbackDeath_001
 * @tc.desc: test HandleAuthExpiredCallbackDeath with not ready, null remote and matched callback.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, HandleAuthExpiredCallbackDeath_001, TestSize.Level2)
{
    sptr<TestExpiredCallbackStub> expiredCallbackStub = sptr<TestExpiredCallbackStub>(new TestExpiredCallbackStub());
    sptr<ExpiredCallbackProxy> proxy = sptr<ExpiredCallbackProxy>(
        new ExpiredCallbackProxy(expiredCallbackStub->AsObject()));
    bgContinuousTaskMgr_->expiredCallbackMap_.clear();
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
    bgContinuousTaskMgr_->expiredCallbackMap_["default"] = proxy;
    std::shared_ptr<BannerNotificationRecord> bannerNotification = std::make_shared<BannerNotificationRecord>();
    bannerNotification->SetNotificationId(1);
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace("default", bannerNotification);

    // Given: manager is not ready
    bgContinuousTaskMgr_->isSysReady_.store(false);
    // When: handle expired callback death
    bgContinuousTaskMgr_->HandleAuthExpiredCallbackDeath(proxy->AsObject());
    // Then: expired callback and auth record are kept
    EXPECT_EQ(bgContinuousTaskMgr_->expiredCallbackMap_.size(), 1);
    EXPECT_EQ(bgContinuousTaskMgr_->bannerNotificationRecord_.size(), 1);

    // Given: manager is ready and remote is null
    bgContinuousTaskMgr_->isSysReady_.store(true);
    // When: handle expired callback death with null remote
    bgContinuousTaskMgr_->HandleAuthExpiredCallbackDeath(nullptr);
    // Then: expired callback and auth record are kept
    EXPECT_EQ(bgContinuousTaskMgr_->expiredCallbackMap_.size(), 1);
    EXPECT_EQ(bgContinuousTaskMgr_->bannerNotificationRecord_.size(), 1);

    // When: handle expired callback death with matched remote
    bgContinuousTaskMgr_->HandleAuthExpiredCallbackDeath(proxy->AsObject());
    // Then: expired callback and auth record are both removed
    EXPECT_TRUE(bgContinuousTaskMgr_->expiredCallbackMap_.empty());
    EXPECT_TRUE(bgContinuousTaskMgr_->bannerNotificationRecord_.empty());
}

class RecordingExpiredCallbackStub : public ExpiredCallbackStub {
public:
    ErrCode OnExpired() override { return ERR_OK; }
    ErrCode OnExpiredAuth(int32_t authResult) override
    {
        lastAuthResult_ = authResult;
        called_ = true;
        return ERR_OK;
    }
    int32_t lastAuthResult_ = -1;
    bool called_ = false;
};

/**
 * @tc.name: RequestAuthFromUserInner_001
 * @tc.desc: test RequestAuthFromUserInner with CheckAuthParam forward branches.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, RequestAuthFromUserInner_001, TestSize.Level2)
{
    // Given: an auth request record and a recording callback
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->bundleName_ = "bundleName";
    record->userId_ = 100;
    record->appIndex_ = 0;
    record->uid_ = 12100;
    sptr<RecordingExpiredCallbackStub> recordingStub =
        sptr<RecordingExpiredCallbackStub>(new RecordingExpiredCallbackStub());
    sptr<ExpiredCallbackProxy> proxy = sptr<ExpiredCallbackProxy>(
        new ExpiredCallbackProxy(recordingStub->AsObject()));
    int32_t notificationId = -1;
    bgContinuousTaskMgr_->expiredCallbackMap_.clear();
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();

    // Given: callback is already registered in expired callback map
    bgContinuousTaskMgr_->expiredCallbackMap_["default"] = proxy;
    // When: request auth from user with the same callback
    auto ret = bgContinuousTaskMgr_->RequestAuthFromUserInner(record, proxy, notificationId,
        API_VERSION_REQUEST_SPECIAL_USER_AUTH);
    // Then: return callback exists
    EXPECT_EQ(ret, ERR_BGTASK_CONTINUOUS_CALLBACK_EXISTS);

    // Given: an existsing auth record with module.json not deployed special type
    bgContinuousTaskMgr_->expiredCallbackMap_.clear();
    std::shared_ptr<BannerNotificationRecord> bannerNotification = std::make_shared<BannerNotificationRecord>();
    bannerNotification->SetBundleName("bundleName");
    bannerNotification->SetUserId(100);
    bannerNotification->SetAppIndex(0);
    bannerNotification->SetAuthResult(UserAuthResult::NOT_SUPPORTED);
    bgContinuousTaskMgr_->bannerNotificationRecord_.emplace("default", bannerNotification);
    // When: request auth from user again
    ret = bgContinuousTaskMgr_->RequestAuthFromUserInner(record, proxy, notificationId,
        API_VERSION_REQUEST_SPECIAL_USER_AUTH);
    // Then: return not deploy special scenario processing
    EXPECT_EQ(ret, ERR_BGTASK_CONTINUOUS_NOT_DEPLOY_SPECIAL_SCENARIO_PROCESSING);

    // Given: the existsing auth record is granted always
    bannerNotification->SetAuthResult(UserAuthResult::GRANTED_ALWAYS);
    // When: request auth from user again
    ret = bgContinuousTaskMgr_->RequestAuthFromUserInner(record, proxy, notificationId,
        API_VERSION_REQUEST_SPECIAL_USER_AUTH);
    // Then: auth result is directly triggered via callback
    EXPECT_EQ(ret, ERR_BGTASK_CONTINUOUS_TRIGGER_CALLBACK);
    EXPECT_TRUE(recordingStub->called_);
    EXPECT_EQ(recordingStub->lastAuthResult_, static_cast<int32_t>(UserAuthResult::GRANTED_ALWAYS));

    // Given: the existsing auth record is not determined and banner notification may exist
    bannerNotification->SetAuthResult(UserAuthResult::NOT_DETERMINED);
    // When: request auth from user again
    ret = bgContinuousTaskMgr_->RequestAuthFromUserInner(record, proxy, notificationId,
        API_VERSION_REQUEST_SPECIAL_USER_AUTH);
    // Then: return banner notification exist or authorized
    EXPECT_EQ(ret, ERR_BGTASK_CONTINUOUS_BANNER_NOTIFICATION_EXIST_OR_AUTHORIZED);

    // Clean up
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();
}

/**
 * @tc.name: RequestAuthFromUserInner_002
 * @tc.desc: test RequestAuthFromUserInner with dialog api version and module.json not deployed.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, RequestAuthFromUserInner_002, TestSize.Level2)
{
    // Given: an auth request record and a fresh recording callback, no auth record exists
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->bundleName_ = "bundleName";
    record->userId_ = 100;
    record->appIndex_ = 0;
    record->uid_ = 12100;
    sptr<RecordingExpiredCallbackStub> recordingStub =
        sptr<RecordingExpiredCallbackStub>(new RecordingExpiredCallbackStub());
    sptr<ExpiredCallbackProxy> proxy = sptr<ExpiredCallbackProxy>(
        new ExpiredCallbackProxy(recordingStub->AsObject()));
    int32_t notificationId = -1;
    bgContinuousTaskMgr_->expiredCallbackMap_.clear();
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();

    // When: request auth from user with dialog api version (mock CheckApplySpecial returns false)
    auto ret = bgContinuousTaskMgr_->RequestAuthFromUserInner(record, proxy, notificationId,
        API_VERSION_REQUEST_SPECIAL_USER_AUTH_BY_DIALOG);
    // Then: app is not supported and callback receives NOT_SUPPORTED auth result
    EXPECT_EQ(ret, ERR_BGTASK_CONTINUOUS_NOT_DEPLOY_SPECIAL_SCENARIO_PROCESSING);
    EXPECT_TRUE(recordingStub->called_);
    EXPECT_EQ(recordingStub->lastAuthResult_, static_cast<int32_t>(UserAuthResult::NOT_SUPPORTED));
    // Then: notificationId is assigned with record uid before the module.json check
    EXPECT_EQ(notificationId, 12100);
    // Then: neither callback nor auth record is registered
    EXPECT_TRUE(bgContinuousTaskMgr_->expiredCallbackMap_.empty());
    EXPECT_TRUE(bgContinuousTaskMgr_->bannerNotificationRecord_.empty());
}

/**
 * @tc.name: RequestAuthFromUserInner_003
 * @tc.desc: test RequestAuthFromUserInner with banner notification content build fail.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, RequestAuthFromUserInner_003, TestSize.Level2)
{
    // Given: an auth request record and a fresh callback, no auth record exists
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->bundleName_ = "bundleName";
    record->userId_ = 100;
    record->appIndex_ = 0;
    record->uid_ = 12100;
    sptr<RecordingExpiredCallbackStub> recordingStub =
        sptr<RecordingExpiredCallbackStub>(new RecordingExpiredCallbackStub());
    sptr<ExpiredCallbackProxy> proxy = sptr<ExpiredCallbackProxy>(
        new ExpiredCallbackProxy(recordingStub->AsObject()));
    int32_t notificationId = -1;
    bgContinuousTaskMgr_->expiredCallbackMap_.clear();
    bgContinuousTaskMgr_->bannerNotificationRecord_.clear();

    // When: request auth from user with api version 22 (mock GetMainAbilityLabel returns "label",
    // mock bundle info has no hap module resource, so banner notification content build fails)
    auto ret = bgContinuousTaskMgr_->RequestAuthFromUserInner(record, proxy, notificationId,
        API_VERSION_REQUEST_SPECIAL_USER_AUTH);
    // Then: return banner notification build fail
    EXPECT_EQ(ret, ERR_BGTASK_CONTINUOUS_BANNER_NOTIFICATION_FAIL);
    // Then: app name is filled by CheckAuthParam before banner notification build
    EXPECT_EQ(record->appName_, "label");
    // Then: neither callback nor auth record is registered
    EXPECT_TRUE(bgContinuousTaskMgr_->expiredCallbackMap_.empty());
    EXPECT_TRUE(bgContinuousTaskMgr_->bannerNotificationRecord_.empty());
}

/**
 * @tc.name: SendNotification_001
 * @tc.desc: test SendNotification with empty sub notification text, text verify fail and normal publish.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, SendNotification_001, TestSize.Level2)
{
    int32_t uid = 900;
    bgContinuousTaskMgr_->liveViewInfo_.clear();

    // Given: a sub record whose notification text is suppressed by live view
    std::shared_ptr<ContinuousTaskRecord> subRecord = std::make_shared<ContinuousTaskRecord>();
    subRecord->uid_ = uid;
    subRecord->isByStartContinuousTask_ = true;
    subRecord->progressInfo_ = std::make_shared<ProgressInfo>();
    subRecord->progressInfo_->SetTitle("test");
    subRecord->bgModeIds_ = {BackgroundMode::DATA_TRANSFER};
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    std::string notificationText {""};

    // Given: PROGRESS live view is active, CheckNotificationText returns ERR_OK with empty text
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "PROGRESS");
    // When: send sub notification with empty suppressed text
    auto ret = bgContinuousTaskMgr_->SendNotification(subRecord, record, "Entry", true);
    // Then: sub notification is skipped with ERR_OK
    EXPECT_EQ(ret, ERR_OK);

    // Given: live view is cancelled and continuous task text is cleared
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    bgContinuousTaskMgr_->continuousTaskText_.clear();
    // When: send main notification but notification text verify fails
    ret = bgContinuousTaskMgr_->SendNotification(subRecord, record, "Entry", false);
    // Then: verify failure is forwarded
    EXPECT_EQ(ret, ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);

    // Given: continuous task text is restored
    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskText_), PROMPT_NUMS, "bgmode_test");
    // When: send main notification and sub notification in normal case
    ret = bgContinuousTaskMgr_->SendNotification(subRecord, record, "Entry", false);
    EXPECT_EQ(ret, ERR_OK);
    ret = bgContinuousTaskMgr_->SendNotification(subRecord, record, "Entry", true);
    EXPECT_EQ(ret, ERR_OK);

    bgContinuousTaskMgr_->liveViewInfo_.clear();
}

/**
 * @tc.name: SendLiveViewAndOtherNotification_001
 * @tc.desc: test SendLiveViewAndOtherNotification with empty prompt, empty appName and active live view.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, SendLiveViewAndOtherNotification_001, TestSize.Level2)
{
    int32_t uid = 901;
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();

    // Given: a continuous task record with live view progress info
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    record->isByStartContinuousTask_ = true;
    record->progressInfo_ = std::make_shared<ProgressInfo>();
    record->progressInfo_->SetTitle("test");
    record->bgModeIds_ = {BackgroundMode::DATA_TRANSFER};

    // Given: continuous task text is empty
    bgContinuousTaskMgr_->continuousTaskText_.clear();
    // When: send live view and other notification
    auto ret = bgContinuousTaskMgr_->SendLiveViewAndOtherNotification(record);
    // Then: return notification verify failed
    EXPECT_EQ(ret, ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);

    // Given: continuous task text is restored but uid is not in cached bundle infos
    std::fill_n(std::back_inserter(bgContinuousTaskMgr_->continuousTaskText_), PROMPT_NUMS, "bgmode_test");
    ret = bgContinuousTaskMgr_->SendLiveViewAndOtherNotification(record);
    // Then: return notification verify failed due to empty appName
    EXPECT_EQ(ret, ERR_BGTASK_NOTIFICATION_VERIFY_FAILED);

    // Given: cached bundle info provides appName and live view is already publishing
    CachedBundleInfo info = CachedBundleInfo();
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(uid, info);
    bgContinuousTaskMgr_->SetLiveViewInfo(uid, true, "PROGRESS");
    // When: send live view and other notification while live view is active
    ret = bgContinuousTaskMgr_->SendLiveViewAndOtherNotification(record);
    // Then: notification already published by live view, return OK directly
    EXPECT_EQ(ret, ERR_OK);

    bgContinuousTaskMgr_->liveViewInfo_.clear();
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
}

/**
 * @tc.name: SendLiveViewAndOtherNotification_002
 * @tc.desc: test SendLiveViewAndOtherNotification full path with main and sub notification published.
 * @tc.type: FUNC
 * @tc.require:
 */
HWTEST_F(BgContinuousTaskMgrTest, SendLiveViewAndOtherNotification_002, TestSize.Level2)
{
    int32_t uid = 902;
    bgContinuousTaskMgr_->liveViewInfo_.clear();
    bgContinuousTaskMgr_->cachedBundleInfos_.clear();

    // Given: a continuous task record with DATA_TRANSFER and LOCATION modes, no live view active
    std::shared_ptr<ContinuousTaskRecord> record = std::make_shared<ContinuousTaskRecord>();
    record->uid_ = uid;
    record->isByStartContinuousTask_ = true;
    record->progressInfo_ = std::make_shared<ProgressInfo>();
    record->progressInfo_->SetTitle("test");
    record->bgModeIds_ = {BackgroundMode::DATA_TRANSFER, BackgroundMode::LOCATION};

    // Given: cached bundle info provides non-empty appName
    CachedBundleInfo info = CachedBundleInfo();
    info.appName_ = "Entry";
    bgContinuousTaskMgr_->cachedBundleInfos_.emplace(uid, info);

    // When: send live view and other notification, main notification for DATA_TRANSFER
    // and sub notification for LOCATION are both published
    auto ret = bgContinuousTaskMgr_->SendLiveViewAndOtherNotification(record);
    // Then: both notifications are sent successfully
    EXPECT_EQ(ret, ERR_OK);

    bgContinuousTaskMgr_->cachedBundleInfos_.clear();
}
}  // namespace BackgroundTaskMgr
}  // namespace OHOS
