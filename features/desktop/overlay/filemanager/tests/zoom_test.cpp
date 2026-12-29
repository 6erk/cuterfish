// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "testutil.h"

#include "chooser/chooserwindow.h"
#include "chooser/filechooser.h"
#include "core/preferences.h"
#include "model/foldermodel.h"
#include "views/folderpage.h"
#include "views/folderview.h"
#include "views/folderwindow.h"
#include "views/gridview.h"
#include "views/listview.h"

#include "base/json.h"
#include "base/url.h"
#include "ui/application.h"
#include "ui/header_button.h"
#include "ui/test_input.h"
#include "ui/window.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>

using namespace cutefish;
using fmtest::runUntil;

extern ui::Application* s_app;

namespace {

class WindowHost : public fm::FileManagerHost
{
public:
    fm::FolderWindow* openFolderWindow(const fm::FolderPage::Start&, ui::Window*) override { return nullptr; }
    void openFolders(const std::vector<std::string>&) override {}
    void showProperties(const fm::FileItemList&, ui::Window*) override {}
    void showOpenWith(const std::string&, ui::Window*) override {}
    void confirmDelete(const std::vector<std::string>&, ui::Window*) override {}
    void confirmEmptyTrash(ui::Window*) override {}
    void confirmLaunch(const std::string&, ui::Window*) override {}
    void windowClosed(fm::FolderWindow*) override {}
};

ui::View* findView(ui::View* view, const std::string& name)
{
    if (!view)
        return nullptr;
    if (view->name() == name)
        return view;
    for (const auto& child : view->children()) {
        if (ui::View* found = findView(child.get(), name))
            return found;
    }
    return nullptr;
}

ui::PointF centerOf(ui::View* view)
{
    return view->mapToWindow({view->geometry().width / 2, view->geometry().height / 2});
}

} // namespace

// The grid's zoom buttons and keys scale the icons and previews in steps,
// stop at the limits and return to the default size.
TEST(ZoomTest, GridZoomsByButtonAndKey)
{
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    fmtest::writeFile(directory.filePath("note.txt"));
    std::filesystem::create_directory(directory.filePath("Folder"));
    auto& preferences = fm::Preferences::instance();
    preferences.setViewMethod(fm::Preferences::Grid);
    preferences.setGridIconSize(fm::Preferences::kDefaultGridIconSize);

    WindowHost host;
    fm::FolderPage::Start start;
    start.url = base::url::fromLocalFile(directory.path());
    fm::FolderWindow folderWindow(&host, start, {720, 500});
    ui::Window& window = folderWindow.window();
    folderWindow.show();
    window.grab();
    fm::FolderModel& model = folderWindow.currentPage()->model();
    ASSERT_TRUE(runUntil(s_app->loop(), [&] { return model.status() == fm::FolderModel::Status::Ready; }));
    window.grab();

    auto* view = dynamic_cast<fm::FolderGridView*>(folderWindow.currentPage()->view());
    auto* zoomIn = dynamic_cast<ui::HeaderButton*>(findView(window.contentView(), "zoomInButton"));
    auto* zoomOut = dynamic_cast<ui::HeaderButton*>(findView(window.contentView(), "zoomOutButton"));
    ASSERT_TRUE(view && zoomIn && zoomOut);
    EXPECT_DOUBLE_EQ(view->iconSize(), 64);
    EXPECT_TRUE(zoomIn->isEnabled());
    EXPECT_TRUE(zoomOut->isEnabled());

    ui::TestInput::click(window, centerOf(zoomIn));
    EXPECT_GT(preferences.gridIconSize(), 64);
    EXPECT_DOUBLE_EQ(view->iconSize(), preferences.gridIconSize());
    window.grab();

    ui::TestInput::typeKey(window, '=', ui::ControlModifier);
    EXPECT_GT(preferences.gridIconSize(), 70);
    ui::TestInput::typeKey(window, '-', ui::ControlModifier);
    const double afterDown = preferences.gridIconSize();
    EXPECT_LT(afterDown, 80);
    ui::TestInput::typeKey(window, '0', ui::ControlModifier);
    EXPECT_DOUBLE_EQ(preferences.gridIconSize(), 64);
    EXPECT_DOUBLE_EQ(view->iconSize(), 64);

    // Zooming out stops at the smallest icon; the button turns off there.
    for (int i = 0; i < 40; ++i)
        ui::TestInput::typeKey(window, '-', ui::ControlModifier);
    EXPECT_LT(preferences.gridIconSize(), 64);
    EXPECT_GE(preferences.gridIconSize(), 22);
    window.grab();
    EXPECT_FALSE(zoomOut->isEnabled());
    EXPECT_TRUE(zoomIn->isEnabled());
    for (int i = 0; i < 60; ++i)
        ui::TestInput::typeKey(window, '=', ui::ControlModifier);
    EXPECT_DOUBLE_EQ(preferences.gridIconSize(), 256);
    window.grab();
    EXPECT_FALSE(zoomIn->isEnabled());
    ui::TestInput::typeKey(window, '0', ui::ControlModifier);
    EXPECT_DOUBLE_EQ(preferences.gridIconSize(), 64);
}

// The list's rows, icons and thumbnails grow and shrink together.
TEST(ZoomTest, ListZoomsRowsAndIcons)
{
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    fmtest::writeFile(directory.filePath("note.txt"));
    fmtest::writeFile(directory.filePath("second.txt"));
    auto& preferences = fm::Preferences::instance();
    preferences.setViewMethod(fm::Preferences::List);
    preferences.setListIconSize(fm::Preferences::kDefaultListIconSize);

    WindowHost host;
    fm::FolderPage::Start start;
    start.url = base::url::fromLocalFile(directory.path());
    fm::FolderWindow folderWindow(&host, start, {720, 500});
    ui::Window& window = folderWindow.window();
    folderWindow.show();
    window.grab();
    fm::FolderModel& model = folderWindow.currentPage()->model();
    ASSERT_TRUE(runUntil(s_app->loop(), [&] { return model.status() == fm::FolderModel::Status::Ready; }));
    window.grab();

    auto* view = dynamic_cast<fm::FolderListView*>(folderWindow.currentPage()->view());
    ASSERT_NE(view, nullptr);
    const double rowBefore = view->rowRect(0).height;
    EXPECT_DOUBLE_EQ(view->columns().iconSize, 22);
    EXPECT_FALSE(findView(window.contentView(), "zoomInButton") == nullptr);

    auto* zoomIn = dynamic_cast<ui::HeaderButton*>(findView(window.contentView(), "zoomInButton"));
    ASSERT_NE(zoomIn, nullptr);
    ui::TestInput::click(window, centerOf(zoomIn));
    EXPECT_GT(view->columns().iconSize, 22);
    EXPECT_GT(view->rowRect(0).height, rowBefore);
    EXPECT_DOUBLE_EQ(preferences.listIconSize(), view->columns().iconSize);
    window.grab();

    ui::TestInput::typeKey(window, '=', ui::ControlModifier);
    EXPECT_GT(view->columns().iconSize, 25);
    ui::TestInput::typeKey(window, '-', ui::ControlModifier);
    ui::TestInput::typeKey(window, '0', ui::ControlModifier);
    EXPECT_DOUBLE_EQ(view->columns().iconSize, 22);
    EXPECT_DOUBLE_EQ(view->rowRect(0).height, rowBefore);

    for (int i = 0; i < 40; ++i)
        ui::TestInput::typeKey(window, '=', ui::ControlModifier);
    EXPECT_DOUBLE_EQ(view->columns().iconSize, 64);
    window.grab();
    auto* zoomInButton = dynamic_cast<ui::HeaderButton*>(findView(window.contentView(), "zoomInButton"));
    auto* zoomOutButton = dynamic_cast<ui::HeaderButton*>(findView(window.contentView(), "zoomOutButton"));
    ASSERT_TRUE(zoomInButton && zoomOutButton);
    EXPECT_FALSE(zoomInButton->isEnabled());
    EXPECT_TRUE(zoomOutButton->isEnabled());
    preferences.setViewMethod(fm::Preferences::Grid);
}

// The select-files dialog switches between list and icon cards, and zooms
// its icons in both views, without changing the browser windows' view.
TEST(ZoomTest, ChooserHasCardsViewAndZoom)
{
    fmtest::TemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    fmtest::writeFile(directory.filePath("first.txt"));
    fmtest::writeFile(directory.filePath("second.txt"));
    std::filesystem::create_directory(directory.filePath("Documents"));

    auto& preferences = fm::Preferences::instance();
    preferences.setViewMethod(fm::Preferences::Grid);
    preferences.setChooserViewMethod(fm::Preferences::List);
    preferences.setGridIconSize(fm::Preferences::kDefaultGridIconSize);
    preferences.setListIconSize(fm::Preferences::kDefaultListIconSize);

    base::json::Value request = *base::json::Value::parse(R"({"mode":"OpenFile", "multiple":true})");
    request.insert("current_folder", directory.path());
    fm::FileChooser chooser(request);
    fm::ChooserWindow chooserWindow(chooser);
    chooserWindow.show();
    ui::Window& window = *chooserWindow.window();
    window.grab();
    fm::FolderModel& model = chooser.folder();
    ASSERT_TRUE(runUntil(s_app->loop(), [&] { return model.status() == fm::FolderModel::Status::Ready; }));
    window.grab();

    auto* icons = dynamic_cast<ui::HeaderButton*>(findView(window.contentView(), "iconsButton"));
    auto* list = dynamic_cast<ui::HeaderButton*>(findView(window.contentView(), "listButton"));
    auto* zoomIn = dynamic_cast<ui::HeaderButton*>(findView(window.contentView(), "zoomInButton"));
    auto* zoomOut = dynamic_cast<ui::HeaderButton*>(findView(window.contentView(), "zoomOutButton"));
    ASSERT_TRUE(icons && list && zoomIn && zoomOut);
    EXPECT_FALSE(icons->geometry().width == 0);
    EXPECT_TRUE(list->isChecked());
    auto* listView = dynamic_cast<fm::FolderListView*>(findView(window.contentView(), "fileList"));
    ASSERT_NE(listView, nullptr);

    // Zoom in the list view.
    ui::TestInput::click(window, centerOf(zoomIn));
    EXPECT_GT(preferences.listIconSize(), 22);
    EXPECT_DOUBLE_EQ(listView->columns().iconSize, preferences.listIconSize());
    window.grab();

    // The cards view: an icon grid in the same place, the browser's view stays.
    ui::TestInput::click(window, centerOf(icons));
    EXPECT_EQ(preferences.chooserViewMethod(), fm::Preferences::Grid);
    EXPECT_EQ(preferences.viewMethod(), fm::Preferences::Grid);
    window.grab();
    EXPECT_TRUE(icons->isChecked());
    EXPECT_FALSE(list->isChecked());
    auto* gridView = dynamic_cast<fm::FolderGridView*>(findView(window.contentView(), "fileList"));
    ASSERT_NE(gridView, nullptr);
    EXPECT_EQ(gridView->model().count(), 3);
    EXPECT_GT(gridView->geometry().width, 100);
    EXPECT_DOUBLE_EQ(gridView->iconSize(), preferences.gridIconSize());

    // Zoom in the cards view.
    const double before = gridView->iconSize();
    ui::TestInput::click(window, centerOf(zoomIn));
    EXPECT_GT(gridView->iconSize(), before);
    EXPECT_DOUBLE_EQ(preferences.gridIconSize(), gridView->iconSize());
    ui::TestInput::typeKey(window, '0', ui::ControlModifier);
    EXPECT_DOUBLE_EQ(gridView->iconSize(), 64);
    window.grab();

    // Selecting and activating a row still reaches the chooser.
    const int documents = [&] {
        for (int row = 0; row < model.count(); ++row) {
            if (model.item(row)->name == "Documents")
                return row;
        }
        return -1;
    }();
    ASSERT_GE(documents, 0);
    model.setSelected(documents);
    EXPECT_NE(chooser.selectionSummary().find("Documents"), std::string::npos);

    // Back to the list; the browser's view method is still its own.
    ui::TestInput::click(window, centerOf(list));
    EXPECT_EQ(preferences.chooserViewMethod(), fm::Preferences::List);
    EXPECT_EQ(preferences.viewMethod(), fm::Preferences::Grid);
    window.grab();
    EXPECT_NE(dynamic_cast<fm::FolderListView*>(findView(window.contentView(), "fileList")), nullptr);
    EXPECT_DOUBLE_EQ(preferences.listIconSize(), 25);

    chooser.cancel();
    preferences.setListIconSize(fm::Preferences::kDefaultListIconSize);
}
