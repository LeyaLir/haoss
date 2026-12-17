var templates = [];

function TemplateField(name, type, multiply) {
  this._name=name;
  this._type=type;
  this._multiply=multiply;
}

TemplateField.prototype.name = function() {
  return this._name;
}

TemplateField.prototype.type = function() {
  return this._type;
}

TemplateField.prototype.multiply = function() {
  return this._multiply;
}

function Template(templatename) {
  if(!templates[templatename]) {
    templates[templatename] = this;
  } else return templates[templatename];
  this._name = templatename;
  this._assoctype = 'none';
  this._assocobj = null;
  this._fields = [];
}

Template.prototype.assoc = function(assoctype, assocobj) {
  if(!((assoctype=='none') | (assoctype=='child') | (assoctype=='children'))) throw new Error("Association type must be either none, or child or children");
  if(!((assocobj==null) | (assocobj instanceof Template) | (assocobj instanceof TemplateField))) throw new Error("Association object must be a Template or TemplateField");
  this._assoctype = assoctype;
  this._assocobj = assocobj;
}

Template.prototype.addfield = function(name, type, multiply) {
  if(!this._fields[name]) this._fields[name] = new TemplateField(name, type, multiply);
  return this._fields[name];
}

Template.prototype.field = function(name) {
  if(this._fields[name]) return this._fields[name];
  return null;
}

Template.prototype.name = function() {
  return this._name;
}

Template.prototype.assoctype = function() {
  return this._assoctype;
}

Template.prototype.assocobj = function() {
  return this._assocobj;
}

var properties = [];

function Property(propertyid) {
  //Search in properties for passed ID and return found, otherwise create new
  if(!properties[propertyid]) {
    properties[propertyid] = this;
  } else return properties[propertyid];
  this._id = propertyid;
  this._value = 0;
  this._dt = new Date();
  this._field = null;
  this._parent = null;
}

Property.prototype.on = function(eventName, handler) {
  if (!this._eventHandlers) this._eventHandlers = {};
  if (!this._eventHandlers[eventName]) {
    this._eventHandlers[eventName] = [];
  }
  this._eventHandlers[eventName].push(handler);
}

Property.prototype.off = function(eventName, handler) {
  var handlers = this._eventHandlers && this._eventHandlers[eventName];
  if (!handlers) return;
  for(var i=0; i<handlers.length; i++) {
    if (handlers[i] == handler) {
      handlers.splice(i--, 1);
    }
  }
}

Property.prototype.trigger = function(eventName /*, ... */) {
  if (!this._eventHandlers || !this._eventHandlers[eventName]) {
    return;
  }

  // call all registered handlers
  var handlers = this._eventHandlers[eventName];
  for (var i = 0; i < handlers.length; i++) {
    handlers[i].apply(this, [].slice.call(arguments, 1));
  }
}

  //get or set property value
Property.prototype.val = function(value, dt) {
  if(!arguments.length) return this._value;
  if(arguments.length>1) {
    if(dt instanceof Date) this._dt.setTime(dt.getTime()); else throw new Error("Second parameter must be a Date class");
  } else this._dt.setTime(Date.now()); //We utilize as less memory and CPU as we can (neither garbage collertor, nor class constructor usage)
  this.trigger('change', value, dt); //call registered events on change
  var old=this._value;
  this._value=value;
  return old;
}

Property.prototype.dt = function() {
  if(!arguments.length) return this._dt;
  throw new Error("This is readonly property");
}

Property.prototype.id = function() {
  if(!arguments.length) return this._id;
  throw new Error("This is readonly property");
}

  //request change of property
Property.prototype.change = function(value, dt) {
  if(!arguments.length) throw new Error("Change property request can't be passed without a value");
  if(arguments.length>1) {
    if(!(dt instanceof Date)) throw new Error("Second parameter must be a Date class");
  } else dt = new Date();
  return; //TODO: Must call write property event
}

Property.prototype.parent = function(parent) {
  if(!arguments.length) return this._parent;
  if(parent instanceof Property) {
    if(this._parent==null) this._parent=parent; else throw new Error("Can't assign another parent to property");
  } else throw new Error("Parent must be object of Property class");
}

Property.prototype.field = function(field) {
  if(!arguments.length) return this._field;
  if(field instanceof TemplateField) {
    if(this._field==null) this._field=field; else throw new Error("Can't assign another template to property");
  } else throw new Error("Field must be object of TemplateField class");
}

function _$(propertyid) {
  return new Property(propertyid);
}

/* Register new property if field registered
 * date must be Date or HTML5 ISO string
*/
function registerProperty(propertyid, parent, field, value, date) {
  var fielddata = field.split('.');
  if(templates[fielddata[0]]) { //has registered template
    var tplfld=templates[fielddata[0]].field(fielddata[1]);
    if(tplfld) {
      var prop=new Property(propertyid); //find or create property
      prop.field(tplfld);
      if(parent!=0) prop.parent(_$(parent));
      if(!(date instanceof Date)) date = new Date(date);
      prop.val(value, date);
      return prop;
    }
  }
  return null;
}
