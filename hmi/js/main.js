function subscribe() {
  var events = new EventSource('/events');
  events.onmessage = function(e) {
    data = $.parseJSON(e.data);
    _$(data.id).val(data.value, new Date(data.dt));
  };
  events.onopen = function(e) {
    console.log('start events');
  };
  events.onerror = function(e) {
    console.log('stop events');
  };
}

function enumerateTree(properties) {
    for(var i=0; i<properties.length; i++) {
      registerProperty(properties[i].id, properties[i].parent, properties[i].fieldname, properties[i].value, properties[i].dt);
      if(properties[i].properties) enumerateTree(properties[i].properties);
    }
}

function readTree(propertyid) {
  var data = {};
  if(propertyid) data.prop=propertyid;
  $.ajax({
    dataType: "json",
    data: data,
    url: "/tree",
    method: "POST"
  })
  .done(function(data) {
    enumerateTree(data.properties);
  });
}

function init() {
  $.ajax({
    dataType: "json",
    url: "/templates",
    method: "POST"
  })
  .done(function(data) {
    for(var i=0; i<data.templates.length; i++) {
      var tpl = new Template(data.templates[i].name);
      for(var j=0; j<data.templates[i].fields.length; j++) {
        tpl.addfield(data.templates[i].fields[j].name, data.templates[i].fields[j].type, data.templates[i].fields[j].multiply);
      }
      var aobj = null;
      if(data.templates[i].assoctemplate) {
        aobj = new Template(data.templates[i].assoctemplate);
        if(data.templates[i].assocfield) {
          aobj = aobj.field(data.templates[i].assocfield);
        }
      }
      tpl.assoc(data.templates[i].assoctype,aobj);
    }
  });
  readTree();
  subscribe();
}
