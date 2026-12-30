#include <cstdio>
#include <FLImaging.h>
#include "../CommonHeader/ErrorPrint.h"

int main() {
	// You must call the following function once
	// before using any features of the FLImaging(R) library
	CLibraryUtilities::Initialize();

	// 3D 객체 선언 // Declare 3D object
	CFL3DObject floSrcObject;

	// 뷰 선언 // Declare view
	CGUIView3DWrap view3DSrc;
	CGUIView3DWrap view3DResult;

	CResult res = EResult_UnknownError;

	do
	{
		// 원본 점군 로드 // Load the source point cloud
		if((res = floSrcObject.Load(L"../../ExampleImages/CylinderDetector3D/bins.fl3do")).IsFail())
		{
			ErrorPrint(res, L"Failed to load ../../ExampleImages/CylinderDetector3D/bins.fl3do.\n");
			break;
		}

		// 뷰 생성 // Create view
		if((res = view3DSrc.Create(0, 0, 640, 640)).IsFail() ||
		   (res = view3DResult.Create(640, 0, 1280, 640)).IsFail())
		{
			ErrorPrint(res, L"Failed to create the source and result 3D views.\n");
			break;
		}

		// 원본 장면을 두 뷰에 표시 // Display the source scene on both views
		if((res = view3DSrc.PushObject(floSrcObject)).IsFail() ||
		   (res = view3DResult.PushObject(floSrcObject)).IsFail())
		{
			ErrorPrint(res, L"Failed to display the source point cloud on the 3D views.\n");
			break;
		}

		// 알고리즘 객체 생성 // Create algorithm object
		CCylinderDetector3D cylinderDetector3D;

		// 검출할 실린더의 반지름 범위와 최대 개수를 설정 // Set the radius range and maximum count of cylinders to detect
		// 작은 실린더의 관측 점도 포함하도록 최소 inlier 개수를 설정
		// Set the minimum inlier count to include the observed points of the small cylinder
		// 법선 유사도, 최소 표면 Coverage 및 정렬 기준을 설정
		// Set the normal similarity, minimum surface coverage and sort criterion
		if((res = cylinderDetector3D.SetSourceObject(floSrcObject)).IsFail() ||
		   (res = cylinderDetector3D.SetMaxCount(9)).IsFail() ||
		   (res = cylinderDetector3D.EnableInlierCountFilter(true)).IsFail() ||
		   (res = cylinderDetector3D.EnableSurfaceCoverageFilter(true)).IsFail() ||
		   (res = cylinderDetector3D.SetMinimumInlierCount(40)).IsFail() ||
		   (res = cylinderDetector3D.SetFitCosineSimilarity(0.98f)).IsFail() ||
		   (res = cylinderDetector3D.SetMinimumSurfaceCoverage(0.25f)).IsFail() ||
		   (res = cylinderDetector3D.SetScoreItem(CCylinderDetector3D::EScoreItem_SurfaceCoverage, ESortOrder_Descending)).IsFail())
		{
			ErrorPrint(res, L"Failed to set the Cylinder Detector 3D source object or detection parameters.\n");
			break;
		}

		// 알고리즘 수행 // Execute the algorithm
		if((res = cylinderDetector3D.Execute()).IsFail())
		{
			ErrorPrint(res, L"Failed to execute Cylinder Detector 3D.\n");
			break;
		}

		// 결과 개수, inlier 개수 및 표면 Coverage 가져오기
		// Get the result count, inlier counts and surface coverages
		const int64_t i64CylinderCount = cylinderDetector3D.GetResultCount();
		CFLArray<int64_t> flaInlierCounts;
		CFLArray<float> flaSurfaceCoverages;

		if((res = cylinderDetector3D.GetResultInlierCounts(flaInlierCounts)).IsFail() ||
		   (res = cylinderDetector3D.GetResultSurfaceCoverages(flaSurfaceCoverages)).IsFail())
		{
			ErrorPrint(res, L"Failed to retrieve the result inlier counts or surface coverages.\n");
			break;
		}

		// 화면에 출력하기 위해 3D View에서 레이어 0번을 얻어옴 // Obtain layer 0 number from 3D view for display
		// 이 객체는 3D 뷰에 속해있기 때문에 따로 해제할 필요가 없음 // This object belongs to a 3D view and does not need to be released separately
		CGUIView3DLayerWrap layer3DSrc = view3DSrc.GetLayer(0);
		CGUIView3DLayerWrap layer3DResult = view3DResult.GetLayer(0);
		CFLString<wchar_t> flsCount;
		flsCount.Format(L"Cylinder Count %lld", i64CylinderCount);

		if((res = layer3DSrc.DrawTextCanvas(CFLPoint<double>(0, 0), L"Source Object", YELLOW, BLACK, 20)).IsFail() ||
		   (res = layer3DResult.DrawTextCanvas(CFLPoint<double>(0, 0), L"Cylinder Detection Result", YELLOW, BLACK, 20)).IsFail() ||
		   (res = layer3DResult.DrawTextCanvas(CFLPoint<double>(0, 30), flsCount, YELLOW, BLACK, 12)).IsFail())
		{
			ErrorPrint(res, L"Failed to draw the view titles or cylinder count.\n");
			break;
		}

		wprintf(L"Cylinder Count: %lld\n", i64CylinderCount);

		for(int64_t i = 0; i < i64CylinderCount; ++i)
		{
			// 결과 실린더를 3D 객체로 표시 // Display the result cylinder as a 3D object
			CFLCylinder3<double> flcy;
			CFL3DObject flo;
			int32_t idx;

			if((res = cylinderDetector3D.GetResultCylinder(flcy, i)).IsFail() ||
			   (res = cylinderDetector3D.GetResultCylinder(flo, i)).IsFail() ||
			   (res = view3DResult.PushObject(flo, &idx)).IsFail())
			{
				ErrorPrint(res, L"Failed to retrieve a result cylinder or display it as a 3D ROI.\n");
				break;
			}

			((CGUIView3DObject*)view3DResult.GetView3DObject(idx))->SetOpacity(0.75f);

			const CFLPoint3<double> flpCenter = flcy.GetCenter3D();
			const TPoint3<double> tpCenter(flpCenter.x, flpCenter.y, flpCenter.z);
			CFLString<wchar_t> flsText;

			// 실린더 중심에는 번호를, 화면 상단에는 상세 결과를 표시
			// Display the index at the cylinder center and the detailed results at the top of the view
			flsText.Format(L"[%lld]", i);

			if((res = layer3DResult.DrawText3D(tpCenter, flsText, YELLOW, BLACK, 12)).IsFail())
			{
				ErrorPrint(res, L"Failed to draw the result cylinder index in 3D.\n");
				break;
			}

			flsText.Format(L"[%lld]  Radius: %.3f  Height: %.3f  Inliers: %lld  Coverage: %.1f%%",
						   i, flcy.flcBase.GetRadius(), flcy.GetHeight(), flaInlierCounts[i], flaSurfaceCoverages[i] * 100.f);

			if((res = layer3DResult.DrawTextCanvas(CFLPoint<double>(0, 50 + 18 * i), flsText, YELLOW, BLACK, 11)).IsFail())
			{
				ErrorPrint(res, L"Failed to draw the result cylinder radius, inlier count and coverage.\n");
				break;
			}

			wprintf(L"[%lld] Center: (%.3f, %.3f, %.3f), Radius: %.3f, Height: %.3f, Inliers: %lld, Coverage: %.1f%%\n",
					i, tpCenter.x, tpCenter.y, tpCenter.z, flcy.flcBase.GetRadius(), flcy.GetHeight(), flaInlierCounts[i], flaSurfaceCoverages[i] * 100.f);
		}

		if(res.IsFail())
			break;

		if((res = view3DSrc.ZoomFit()).IsFail())
		{
			ErrorPrint(res, L"Failed to set the source camera viewpoint or fit the source scene.\n");
			break;
		}

		// 결과 뷰는 원본 뷰와 동일한 시점으로 표시 // Display the result view from the same viewpoint as the source view
		if((res = view3DSrc.SynchronizePointOfView(&view3DResult)).IsFail())
		{
			ErrorPrint(res, L"Failed to copy and synchronize the source and result camera viewpoints.\n");
			break;
		}

		// 뷰 갱신 // Update view
		view3DSrc.Invalidate(true);
		view3DResult.UpdateObject();
		view3DResult.Invalidate(true);


		// 뷰가 종료될 때까지 기다림 // Wait for the views to close
		while(view3DSrc.IsAvailable() && view3DResult.IsAvailable())
			CThreadUtilities::Sleep(1);

		view3DSrc.Destroy();
		view3DResult.Destroy();
	}
	while(false);

	return 0;
}
