-- Execute the Endfield backend script once before this definition.
-- The host sends rows from photo_menu_example::Build using menu.apply(spec),
-- dispatches its returned payload to the C++ Menu, and sends ack on the next tick.
return RenoDXEndfieldMenu.Create({
    id = '__RenoDXPhotoMenuExample',
    title = 'Photo Tools',
    pages = {
        {id = 'Photo', nativeIcon = 'gameSetting_video'},
        {id = 'About', nativeIcon = 'gameSetting_other'},
    },
})
