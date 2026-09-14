#include "PageAssistant.h"

// sam may be null (no voice registered, bench tools): Say() then does
// nothing and the mouth stays shut.
PageAssistant::PageAssistant(IDrzSam* sam) : DisplayPage("assistant"), sam(sam) {
  gfx = DrzGraphics::Get();
  engine = DrzEngine::Get();
  inputs = DrzInputs::Get();
}

void PageAssistant::ReadInputs() {

  if(
    inputs->GetKey(Key::K1).isPressed || 
    inputs->GetKey(Key::K2).isPressed || 
    inputs->GetKey(Key::K3).isPressed || 
    inputs->GetKey(Key::K4).isPressed
  ) {
    //PageMenu* pageMenu = (PageMenu*) DisplayPageManager::GetPage("menu");
    //pageMenu->StartTimer();
    DisplayPageManager::GoToPage("menu");
  }

  //R: toggle render mode
  if(inputs->GetKey(drz::Key::R).isPressed) {
    ToggleRenderMode();
  }

  // UP: show next triangle
  //if(GetKey(olc::Key::UP).bPressed) {
  //  vanassistant->DbgNextTriangle();
  //}

  // DOWN: show previous triangle
  //if(GetKey(olc::Key::DOWN).bPressed) {
  //  vanassistant->DbgPrevTriangle();
  //}
}


///Load assets, initialize variables, etc

void PageAssistant::Load() { 

  if(gfx == nullptr) {
    std::cerr << "gfx is null" << std::endl;
    exit(1);
  }

  // Setup

  asmText = new AsmText();

  // Load widgets

  starfield = new Starfield(0,0,gfx->GetScreenWidth(), gfx->GetScreenHeight(), NUM_STARS);
  //road = new Road();
  sceneScout3d = new WidgetScoutScene3d(0, 0, gfx->GetScreenWidth(), gfx->GetScreenHeight());
  
  verticalTextAnimator = new VerticalTextAnimator(
    "solidmono4", 
    9, 
    0.1f, 
    1.0f, 
    0.2f,
    0,
    0,
    gfx->GetScreenWidth(), 
    gfx->GetScreenHeight(),
    5,
    6
  );
  


  // Subtitle strip at the bottom: types out the sentence the voice is
  // playing and keeps it up until it has been read (1.5 s after the last
  // letter). The cursor is 11 rows tall, the height of Solid_Mono8pt7b's
  // capitals, so it sits exactly on them (drzengine/docs/text-rendering.md).
  textAnimator = new TTSTextAnimator(sam, "solidmono8", 0.1f, 1.5f, 0.5f, 8, 11, 4, gfx->GetScreenHeight() - 20, gfx->GetScreenWidth() - 8, 6, WHITE, true);
}

void PageAssistant::Activate(DisplayPage* lastPage) {

}

/**
* Update assistant's logic, data, etc
*
* @param elapsedTime time since the last frame in seconds
*/
void PageAssistant::Update(float elapsedTime) {

  
  starfield->Update(elapsedTime);

  textAnimator->Update(elapsedTime);
  verticalTextAnimator->Update();
  //road->Update(elapsedTime);
  
  
  if(verticalTextAnimator->GetQueueSize() <= 4) {
    //fetch next line from asm text and queue it
    auto nextLine = asmText->GetLine();
    verticalTextAnimator->QueueText(nextLine);
  }
  
  // Lip-sync: the jaw follows the level of the voice being played.
  sceneScout3d->SetVoiceLevel(sam != nullptr ? sam->GetLevel() : 0.0f);
  sceneScout3d->Update(elapsedTime);
}

/**
* Render the assistant
*/
void PageAssistant::Render() {

  //Clear screen
  gfx->Clear(BLACK);
  
  starfield->Render(); 
  verticalTextAnimator->DrawText();
  //road->Render(); 
  sceneScout3d->Render();
  textAnimator->Render();
  //faceModel->Render(); 

  DrawTitle();
  //TODO
  //DrawFPS( gfx->GetFPS());
}

// The subtitle follows the TTS queue by itself, nothing to feed here.
bool PageAssistant::Say(const std::string& text) {
  if(sam == nullptr) {
    std::cout << "PageAssistant::Say: no voice" << std::endl;
    return false;
  }
  return sam->Say(text);
}

void PageAssistant::ToggleDebug() {
  bShowDebug = !bShowDebug;
  sceneScout3d->ToggleDebugTriangles();
}

void PageAssistant::ToggleRenderMode() {
  sceneScout3d->ToggleRenderMode();
}

void PageAssistant::ToggleFps() {
  bShowFps = !bShowFps;
}

void PageAssistant::DbgNextTriangle() {
  sceneScout3d->DbgNextTriangle();
}

void PageAssistant::DbgPrevTriangle() {
  sceneScout3d->DbgPrevTriangle();
}

void  PageAssistant::DrawTitle() {
  //engine->FillRect(0,0, engine->GetScreenWidth() , 4, BLACK);
  //engine->SetFont("comp18");
  //engine->DrawText("Van Assistant",4, 20, WHITE);
}

void  PageAssistant::DrawFPS(uint32_t fps) {
  if(bShowFps) {
    //TODO
    gfx->SetFont("solidmono8");
    //engine->SetCursorPos(0, engine->GetScreenHeight()-12);
    auto text = std::to_string(fps);
    auto textsize = gfx->GetTextBounds(text, 0, 0);
    auto x = gfx->GetScreenWidth() - textsize.w - 4;
    auto y = 4;
    gfx->DrawText(text, x, y, YELLOW);
  }
}

