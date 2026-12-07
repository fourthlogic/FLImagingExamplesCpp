#include <cstdio>
#include <FLImaging.h>
#include "../CommonHeader/ErrorPrint.h"

namespace SpacePlanning = FLImaging::ThreeDim::SpacePlanning;

int main()
{
	// You must call the following function once
	// before using any features of the FLImaging(R) library
	CLibraryUtilities::Initialize();


	// 3D 뷰 선언 // Declare 3D views
	CGUIView3DWrap arrView3DResults[3];

	CResult res = EResult_UnknownError;

	do
	{
		// 알고리즘 객체 선언 // Declare algorithm object
		CSpacePlanningStaticSP spacePlanningStaticSP;

		// 팔레트 모서리의 월드 좌표와 적재 높이 설정 // Set world calibration points and stackable height
		if((res = spacePlanningStaticSP.SetCalibrationPoint(SpacePlanning::ECalibrationCorner_LeftNear, CFLPoint3<float>(100.f, 200.f, 0.f))).IsFail() ||
		   (res = spacePlanningStaticSP.SetCalibrationPoint(SpacePlanning::ECalibrationCorner_RightNear, CFLPoint3<float>(108.f, 200.f, 0.f))).IsFail() ||
		   (res = spacePlanningStaticSP.SetCalibrationPoint(SpacePlanning::ECalibrationCorner_RightFar, CFLPoint3<float>(108.f, 208.f, 0.f))).IsFail() ||
		   (res = spacePlanningStaticSP.SetPalletHeight(6.f)).IsFail())
		{
			ErrorPrint(res, "Failed to configure pallet.\n");
			break;
		}

		// 중앙 흡착 그리퍼: 폭·깊이·높이 1.5, 1.5, 1.0, pivot 위 밑면 간격 0.5.
		// Centered suction gripper: width/depth/height 1.5, 1.5, 1.0; bottom offset 0.5 above the pivot.
		// 팔레트·아이템과 같은 단위이며 실제 그리퍼 치수에 맞춰 설정합니다.
		// Use the same units as the pallet/items and adjust these values to the actual gripper.
		if((res = spacePlanningStaticSP.SetApproachClearanceBox(1.5f, 1.5f, 1.f, .5f)).IsFail())
			break;

		// Item spec 설정 (수평 회전 허용) // Set item specs (horizontal rotation allowed)
		SpacePlanning::SItemSpec itemSpec1(3, 4, 3);
		SpacePlanning::SItemSpec itemSpec2(4, 3, 3);
		SpacePlanning::SItemSpec itemSpec3(5, 2, 3);

		if((res = spacePlanningStaticSP.AddItemSpec(itemSpec1)).IsFail() ||
		   (res = spacePlanningStaticSP.AddItemSpec(itemSpec2)).IsFail() ||
		   (res = spacePlanningStaticSP.AddItemSpec(itemSpec3)).IsFail())
		{
			ErrorPrint(res, "Failed to add item spec.\n");
			break;
		}

		// Static list 파라미터 설정 // Set the static list parameters
		SpacePlanning::SStaticListParameters params;
		params.itemCounts.Resize(3);
		params.itemCounts[0] = 4;
		params.itemCounts[1] = 3;
		params.itemCounts[2] = 2;

		if((res = spacePlanningStaticSP.SetStaticListParameters(params)).IsFail())
		{
			ErrorPrint(res, "Failed to set static list parameters.\n");
			break;
		}

		// 같은 item 수량을 직접 순서, 순서 무관, seed shuffle의 세 방식으로 평가
		// Evaluate the same item counts as a direct sequence, order-free supply, and seeded shuffle
		CFLArray<int32_t> flaSequenceA;
		int32_t arrSequenceA[] = { 0, 1, 2, 0, 1, 2, 0, 1, 0 };

		for(int32_t i = 0; i < 9; ++i)
			flaSequenceA.Append(arrSequenceA[i]);

		SpacePlanning::CScoreEvaluationCaseSequenceSP evaluationCaseA(flaSequenceA, 1);
		SpacePlanning::CScoreEvaluationCaseOrderFreeSP evaluationCaseB(params.itemCounts);
		SpacePlanning::CScoreEvaluationCaseShuffledSP evaluationCaseC(params.itemCounts, 2, 20260729ULL);

		if((res = spacePlanningStaticSP.AddScoreEvaluationCase(evaluationCaseA, CFLString<wchar_t>(L"Alternating sequence"))).IsFail() ||
		   (res = spacePlanningStaticSP.AddScoreEvaluationCase(evaluationCaseB, CFLString<wchar_t>(L"Order-free counts"))).IsFail() ||
		   (res = spacePlanningStaticSP.AddScoreEvaluationCase(evaluationCaseC, CFLString<wchar_t>(L"Seeded shuffle"))).IsFail() ||
		   (res = spacePlanningStaticSP.EnableImmediateScoreEvaluation(false)).IsFail())
		{
			ErrorPrint(res, "Failed to configure score-evaluation cases.\n");
			break;
		}

		// Learn은 전략을 준비하고, EvaluateScore mode의 Execute가 같은 case들을 평가
		// Learn prepares strategies; Execute in EvaluateScore mode evaluates the same cases
		if((res = spacePlanningStaticSP.Learn()).IsFail())
		{
			ErrorPrint(res, "Failed to learn.\n");
			break;
		}

		if((res = spacePlanningStaticSP.SetExecutionMode(SpacePlanning::EExecutionMode_EvaluateScore)).IsFail() ||
		   (res = spacePlanningStaticSP.Execute()).IsFail())
		{
			ErrorPrint(res, "Failed to evaluate scores.\n");
			break;
		}

		if(!spacePlanningStaticSP.HasValidScoreEvaluation())
		{
			ErrorPrint(EResult_NoResult, "Score evaluation did not commit results.\n");
			break;
		}

		// 한 고정 strategy에 대해 case별 요약과 실제 배치 순서를 보관
		// Keep each case summary and actual placement order for one fixed strategy
		const SpacePlanning::SSpacePlanningStrategyId sEvaluationStrategyId(SpacePlanning::EStrategyGroup_Search, 0);
		const int32_t i32EvaluationCaseCount = spacePlanningStaticSP.GetScoreEvaluationCaseCount();

		if(i32EvaluationCaseCount != 3)
		{
			ErrorPrint(EResult_NoResult, "Expected three committed score-evaluation cases.\n");
			break;
		}

		SpacePlanning::SScoreEvaluationCaseInfo arrCaseInfos[3];
		SpacePlanning::SScoreEvaluationResult arrEvaluationResults[3];

		for(int32_t i = 0; i < i32EvaluationCaseCount; ++i)
		{
			SpacePlanning::SScoreEvaluationCaseInfo& info = arrCaseInfos[i];
			SpacePlanning::SScoreEvaluationResult& evaluationResult = arrEvaluationResults[i];

			if((res = spacePlanningStaticSP.GetScoreEvaluationCaseInfo(i, info)).IsFail() ||
			   (res = spacePlanningStaticSP.GetScoreEvaluationResult(
				   sEvaluationStrategyId,
				   info.u64CaseId,
				   evaluationResult)).IsFail())
			{
				ErrorPrint(res, "Failed to get score-evaluation results.\n");
				break;
			}

			wprintf(
				L"Case %c - %ls: placed %d/%d, utilization %.2f%%\n",
				L'A' + i,
				info.flsName.GetString(),
				evaluationResult.i32PlacedItemCount,
				info.i32TotalItemCount,
				evaluationResult.f64VolumeUtilization * 100.0);
		}

		if(res.IsFail())
			break;

		CFL3DObjectGroup arrFlogItems[3];
		// Online 전략의 별도 객체에 평가 배치를 재현 // Replay evaluated placements with an Online strategy, without learned planner constraints
		for(int32_t i = 0; i < i32EvaluationCaseCount; ++i)
		{
			CSpacePlanningStaticSP replay;
			if((res = replay.Assign(spacePlanningStaticSP)).IsFail() ||
			   (res = replay.SelectStrategy(SpacePlanning::SSpacePlanningStrategyId(SpacePlanning::EStrategyGroup_Online, 0))).IsFail() ||
			   (res = replay.SetExecutionMode(SpacePlanning::EExecutionMode_Interactive)).IsFail() ||
			   (res = replay.ClearInteractiveStates()).IsFail() ||
			   (res = replay.Execute()).IsFail())
				break;

			for(int64_t j = 0; j < arrEvaluationResults[i].flpaPlacements.GetCount(); ++j)
			{
				const SpacePlanning::SPlacementInfo& placement = arrEvaluationResults[i].flpaPlacements[j];
				if((res = replay.PushItem(placement.i32ItemIndex)).IsFail() ||
				   (res = replay.AddPlacement(placement)).IsFail())
					break;
			}

			if(res.IsFail())
				break;

			if((res = replay.Get3DObject(arrFlogItems[i])).IsFail())
				break;
		}

		if(res.IsFail())
		{
			ErrorPrint(res, "Failed to replay score-evaluation placements.\n");
			break;
		}

		const int32_t i32ViewWidth = 600;
		const int32_t i32ViewHeight = 500;
		const int32_t i32PalletIndex = spacePlanningStaticSP.GetItemSpecCount();

		for(int32_t i = 0; i < i32EvaluationCaseCount; ++i)
		{
			CGUIView3DWrap& view3DResult = arrView3DResults[i];
			const SpacePlanning::SScoreEvaluationCaseInfo& info = arrCaseInfos[i];
			const SpacePlanning::SScoreEvaluationResult& evaluationResult = arrEvaluationResults[i];

			if((res = view3DResult.Create(i32ViewWidth * i, 0, i32ViewWidth * (i + 1), i32ViewHeight)).IsFail())
			{
				ErrorPrint(res, "Failed to create a 3D view.\n");
				break;
			}

			view3DResult.SetRenderingTransparencyMode(ERenderingTransparencyMode_DepthPeelingOIT);
			view3DResult.SetRenderingResolutionScale(2);

			// 결과 뷰에 해당 case의 world-space 오브젝트 추가
			// Push this case's world-space objects to its result view
			for(int32_t j = 0; j < arrFlogItems[i].GetObjectCount(); ++j)
			{
				int32_t i32ObjIndex = 0;
				view3DResult.PushObject(*arrFlogItems[i].GetObjectByIndex(j), &i32ObjIndex);
				((CGUIView3DObject*)view3DResult.GetView3DObject(i32ObjIndex))->SetOpacity(j == i32PalletIndex ? 0.15f : 0.6f);
			}

			// 화면에 출력하기 위해 3D 뷰에서 레이어 0번을 얻어옴 // Obtain layer 0 from the 3D view for display
			// 이 객체는 뷰에 속해있기 때문에 따로 해제할 필요가 없음 // This object belongs to the view and does not need to be released separately
			CGUIView3DLayerWrap layer3DResult = view3DResult.GetLayer(0);

			CFLString<wchar_t> flsTitle;
			flsTitle.Format(L"Case %c - %s", L'A' + i, info.flsName.GetString());
			layer3DResult.DrawTextCanvas(CFLPoint<double>(0, 0), flsTitle, YELLOW, BLACK, 20);

			// 결과 정보를 3D 뷰에 텍스트로 표시 // Draw result summary text on the 3D view
			CFLString<wchar_t> flsResultInfo;
			flsResultInfo.Format(
				L"Evaluation strategy: group=%d, id=%d\n"
				L"Placed items: %d/%d\n"
				L"Volume utilization: %.1f%%\n"
				L"World coordinates: top-face pivot",
				(int32_t)sEvaluationStrategyId.eGroup,
				sEvaluationStrategyId.i32IDInStrategy,
				evaluationResult.i32PlacedItemCount,
				info.i32TotalItemCount,
				evaluationResult.f64VolumeUtilization * 100.0);

			layer3DResult.DrawTextCanvas(CFLPoint<double>(0, 25), flsResultInfo, YELLOW, BLACK, 16);

			view3DResult.ZoomFit();
			view3DResult.Invalidate(true);
		}

		if(res.IsFail())
			break;

		for(int32_t i = 1; i < i32EvaluationCaseCount; ++i)
		{
			arrView3DResults[0].SynchronizePointOfView(&arrView3DResults[i]);
			arrView3DResults[0].SynchronizeWindow(&arrView3DResults[i]);
		}

		// 3D 뷰 중 하나가 종료될 때까지 기다림 // Wait until any of the three 3D views is closed
		bool bAllViewsAvailable = false;
		do
		{
			bAllViewsAvailable = true;
			for(int32_t i = 0; i < i32EvaluationCaseCount; ++i)
				bAllViewsAvailable = bAllViewsAvailable && arrView3DResults[i].IsAvailable();

			if(bAllViewsAvailable)
				CThreadUtilities::Sleep(1);
		}
		while(bAllViewsAvailable);
	}
	while(false);

	return 0;
}
