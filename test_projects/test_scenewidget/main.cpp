
#include <DrzEngine_PGE.h>
#include <DrzGraphics.h>

#include <cstdint>
#include <string>
#include <iostream>

#include "include/SceneWidget.h"

using namespace drz;

#include "Scout.h"

class TestApp: public IDrzEngineApp {
  public:

    TestApp() {
      std::cout << "TestApp constructor called" << std::endl;
      gfx = DrzGraphics::Get();
    }

    ~TestApp(){
      std::cout << "TestApp destructor called" << std::endl;
    } 

    void Setup() {
      std::cout << "TestApp::Setup called" << std::endl;

      // Initialize the Scout model
      scoutModel = Scout();
      sceneWidget = new SceneWidget(0, 0, gfx->GetScreenWidth(), gfx->GetScreenHeight());

      for(auto& model : scoutModel.GetModels()) {
        sceneWidget->AddModel(model);
      }
      scoutModel.SetJawOpening(0.5f);
      sceneWidget->Load();
    }

    void Update(float elapsedTime) {
      scoutModel.Update(elapsedTime);
      sceneWidget->Update(elapsedTime);
      gfx->Clear(drz::BLACK);
      sceneWidget->Render();
    }

    bool Command(const std::string& command) {
      std::cout << "Command: " << command << std::endl;
      return false; // Command not handled
    }

    bool Data(const uint8_t* data, size_t size) {
      std::cout << "TestApp::Data called with size: " << size << std::endl;
      // Process data here
      return false; // Data not handled
    }

  private:
    SceneWidget* sceneWidget = nullptr;
    IDrzGraphics* gfx = nullptr;
    Scout scoutModel;
};

int main(){
  IDrzEngine* drzenginepge = new DrzEngine_PGE(320, 240, 2);
  TestApp* testapp = new TestApp();
  
  DrzEngine::UseApp(testapp);
  DrzEngine::Setup();  
  DrzEngine::Start();
  return 0;
}
