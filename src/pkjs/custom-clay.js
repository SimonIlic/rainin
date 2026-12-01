/*
Runs inside the settings page (Clay serializes this function, so it can't use
anything from the surrounding file). Shows the place field only for a fixed
location, says which place is currently in use, and shows where the weather
was last fetched for (for debugging).
*/
module.exports = function() {
    var clayConfig = this;

    clayConfig.on(clayConfig.EVENTS.AFTER_BUILD, function() {
        var mode = clayConfig.getItemByMessageKey('LOCATION_MODE');
        var place = clayConfig.getItemByMessageKey('LOCATION_NAME');
        var status = clayConfig.getItemById('PLACE_STATUS');
        var current = clayConfig.meta.userData.place;

        clayConfig.getItemById('LAST_FETCH').set(clayConfig.meta.userData.lastFetch || '');

        function update() {
            if (mode.get() === 'fixed') {
                place.show();
                status.set(current ? 'Now using: ' + current : '');
                if (current) status.show(); else status.hide();
            } else {
                place.hide();
                status.hide();
            }
        }

        update();
        mode.on('change', update);
    });
};
