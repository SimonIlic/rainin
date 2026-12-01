/*
Settings page, built with Clay. Theme is sent to the watch; location is used
on the phone only.
*/
module.exports = [
    {
        type: 'heading',
        defaultValue: 'Rainin'
    },
    {
        type: 'section',
        items: [
            {
                type: 'heading',
                defaultValue: 'Theme'
            },
            {
                type: 'radiogroup',
                messageKey: 'THEME_MODE',
                defaultValue: '0',
                options: [
                    { label: 'Auto: dark after sunset', value: '0' },
                    { label: 'Light', value: '1' },
                    { label: 'Dark', value: '2' }
                ]
            },
            {
                type: 'text',
                defaultValue: 'Black-and-white Pebbles always use the light theme.'
            }
        ]
    },
    {
        type: 'section',
        items: [
            {
                type: 'heading',
                defaultValue: 'Location'
            },
            {
                type: 'radiogroup',
                messageKey: 'LOCATION_MODE',
                defaultValue: 'live',
                options: [
                    { label: 'Use my current location', value: 'live' },
                    { label: 'Use a fixed place', value: 'fixed' }
                ]
            },
            {
                type: 'input',
                messageKey: 'LOCATION_NAME',
                label: 'Place',
                description: 'A town or city, or coordinates like 52.37, 4.89.',
                attributes: {
                    placeholder: 'Amsterdam',
                    type: 'text'
                }
            },
            {
                type: 'text',
                id: 'PLACE_STATUS',
                defaultValue: ''
            }
        ]
    },
    {
        type: 'section',
        items: [
            {
                type: 'heading',
                defaultValue: 'Last fetch'
            },
            {
                type: 'text',
                id: 'LAST_FETCH',
                defaultValue: ''
            }
        ]
    },
    {
        type: 'section',
        items: [
            {
                type: 'heading',
                defaultValue: 'Data sources'
            },
            {
                // Open-Meteo's data is CC BY 4.0, which asks for this credit and link
                type: 'text',
                defaultValue: 'Radar nowcast for the next 2 hours: '
                    + '<a href="https://www.buienalarm.nl">Buienalarm</a>.<br>'
                    + 'Forecast for later hours and place search: '
                    + '<a href="https://open-meteo.com/">Weather data by Open-Meteo.com</a> (CC BY 4.0).<br>'
                    + 'Your location is sent to Open-Meteo, and to Buienalarm when you\'re in Europe '
                    + '(the only area its radar covers).'
            }
        ]
    },
    {
        type: 'submit',
        defaultValue: 'Save'
    }
];
